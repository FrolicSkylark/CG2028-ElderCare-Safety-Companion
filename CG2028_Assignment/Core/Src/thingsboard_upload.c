#include "app_config.h"
#include "thingsboard_upload.h"

#if USING_IOT_SERVER
#include "main.h"
#include "app_output.h"
#include "fall_recorder.h"
#include "wifi.h"
#include "network_config.h"
#include <stdio.h>
#include <string.h>

/* Each individual send must fit the Wi-Fi driver's 1200-byte payload limit. */
#define FALL_JSON_SIZE 1200
#define FALL_HEADER_SIZE 512



static struct {
    uint32_t event_number;
    uint64_t event_epoch_ms;
    unsigned int next_bucket;
    uint32_t last_failure;
    int waiting_retry;
    uint8_t server_ip[4];
    char json[FALL_JSON_SIZE];
    char header[FALL_HEADER_SIZE];
} upload;

static uint32_t ReadNetworkWord(const uint8_t *bytes)
{
    uint32_t word = bytes[0];
    word = (word << 8) | bytes[1];
    word = (word << 8) | bytes[2];
    return (word << 8) | bytes[3];
}

static int GetNetworkTime(uint64_t *epoch_ms, uint32_t *tick_ms)
{
    uint8_t ip[4];
    uint8_t request[48] = {0};
    uint8_t response[48] = {0};
    uint16_t sent = 0;
    uint16_t received = 0;

    if (WIFI_GetHostAddress(FALL_NTP_SERVER, ip) != WIFI_STATUS_OK) {
        return -1;
    }
    if (WIFI_OpenClientConnection(FALL_NTP_CONNECTION, WIFI_UDP_PROTOCOL,
            "ntp", ip, 123, 1236) != WIFI_STATUS_OK) {
        WIFI_CloseClientConnection(FALL_NTP_CONNECTION);
        return -1;
    }

    request[0] = 0x23; // NTP version 4, client mode
    /* A request identifier, echoed by the server in its origin timestamp. */
    uint32_t nonce = HAL_GetTick();
    request[40] = 1;
    request[44] = nonce >> 24;
    request[45] = nonce >> 16;
    request[46] = nonce >> 8;
    request[47] = nonce;
    WIFI_Status_t result = WIFI_SendData(FALL_NTP_CONNECTION, request,
            sizeof(request), &sent, FALL_NETWORK_TIMEOUT_MS);
    if (result == WIFI_STATUS_OK && sent == sizeof(request)) {
        result = WIFI_ReceiveData(FALL_NTP_CONNECTION, response,
                sizeof(response), &received, FALL_NETWORK_TIMEOUT_MS);
    }
    *tick_ms = HAL_GetTick();
    WIFI_CloseClientConnection(FALL_NTP_CONNECTION);

    if (result != WIFI_STATUS_OK || received != sizeof(response)
        || (response[0] & 7) != 4 || (response[0] >> 6) == 3
        || response[1] == 0 || response[1] > 15
        || memcmp(response + 24, request + 40, 8) != 0) {
        return -1;
    }

    uint64_t seconds = ReadNetworkWord(response + 40);
    uint64_t fraction = ReadNetworkWord(response + 44);
    /* Unfold the next NTP era (2036 onward); this application assumes 2020+. */
    if (seconds < 2208988800) {
        seconds += 4294967296;
    }
    *epoch_ms = (seconds - 2208988800) * 1000 + ((fraction * 1000) >> 32);
    return 0;
}

static int SendBytes(char *data, const char *part)
{
    uint16_t sent = 0;
    size_t length = strlen(data);
    WIFI_Status_t result = WIFI_SendData(THINGSBOARD_CONNECTION,
            (uint8_t *)data, length, &sent, FALL_NETWORK_TIMEOUT_MS);
    if (result != WIFI_STATUS_OK || sent != length) {
        char message[128];
        unsigned int requested = length;
        snprintf(message, sizeof(message),
                "Black box: %s send failed: WiFi=%d, reported=%u/%u bytes.\r\n",
                part, result, sent, requested);
        UARTSend(message);
        return -1;
    }
    return 0;
}

static int SendBatch(void)
{
    int buckets = FallRecorder_FormatBatch(upload.next_bucket, upload.event_epoch_ms,
            upload.json, sizeof(upload.json));
    if (buckets < 0) {
        UARTSend("Black box: extrema formatting/buffer error.\r\n");
        return -1;
    }
    unsigned int payload_length = strlen(upload.json);
    int length = snprintf(upload.header, sizeof(upload.header),
        "POST /api/v1/" THINGSBOARD_TOKEN "/telemetry HTTP/1.1\r\n"
        "Host: " THINGSBOARD_SERVER_NAME "\r\n"
        "Content-Type: application/json\r\n"
        "Connection: close\r\n"
        "Content-Length: %u\r\n\r\n", payload_length);
    if (length < 0) {
        UARTSend("Black box: HTTP header formatting failed.\r\n");
        return -1;
    }
    size_t header_length = length;
    if (header_length >= sizeof(upload.header)) {
        UARTSend("Black box: HTTP header exceeds buffer.\r\n");
        return -1;
    }
    char message[128];
    snprintf(message, sizeof(message),
            "Black box: buckets %u-%u, body=%u bytes.\r\n",
            upload.next_bucket + 1, upload.next_bucket + buckets, payload_length);
    UARTSend(message);
    WIFI_Status_t open_status = WIFI_OpenClientConnection(THINGSBOARD_CONNECTION, WIFI_TCP_PROTOCOL,
            "thingsboard", upload.server_ip, DEST_PORT_THINGSBOARD,
            SOURCE_PORT_THINGSBOARD);
    if (open_status != WIFI_STATUS_OK) {
        snprintf(message, sizeof(message),
                "Black box: TCP open failed: WiFi=%d.\r\n", open_status);
        UARTSend(message);
        WIFI_CloseClientConnection(THINGSBOARD_CONNECTION);
        return -1;
    }

    int sent_ok = SendBytes(upload.header, "header") == 0
                  && SendBytes(upload.json, "body") == 0;

    int success = 0;
    if (sent_ok) {
        /* Keep partial headers between reads. Never search the body for "200". */
        size_t used = 0;
        upload.header[0] = '\0';
        uint32_t started = HAL_GetTick();
        int headers_complete = 0;
        while (used < sizeof(upload.header) - 1
               && HAL_GetTick() - started < FALL_NETWORK_TIMEOUT_MS) {
            uint16_t received = 0;
            WIFI_Status_t result = WIFI_ReceiveData(THINGSBOARD_CONNECTION,
                    (uint8_t *)upload.header + used,
                    sizeof(upload.header) - 1 - used, &received,
                    FALL_NETWORK_TIMEOUT_MS);
            if (result != WIFI_STATUS_OK || received == 0) {
                unsigned int header_bytes = used;
                snprintf(message, sizeof(message),
                        "Black box: receive failed/empty: WiFi=%d, received=%u, buffered=%u.\r\n",
                        result, received, header_bytes);
                UARTSend(message);
                break;
            }
            used += received;
            upload.header[used] = '\0';
            if (strstr(upload.header, "\r\n\r\n")) {
                int http_status = 0;
                headers_complete = 1;
                if (sscanf(upload.header, "HTTP/%*u.%*u %d", &http_status) == 1) {
                    success = http_status == 200;
                }
                if (!success) {
                    snprintf(message, sizeof(message),
                            "Black box: HTTP status=%d (expected 200).\r\n", http_status);
                    UARTSend(message);
                }
                break;
            }
        }
        if (!headers_complete) {
            UARTSend("Black box: no complete HTTP response headers.\r\n");
        }
    }
    /* A fresh connection per batch avoids reusing a socket with an unread body. */
    WIFI_CloseClientConnection(THINGSBOARD_CONNECTION);
    if (!success) {
        return -1;
    }
    return buckets;
}

static void ScheduleRetry(const char *reason)
{
    char message[100];
    unsigned long retry_ms = FALL_UPLOAD_RETRY_MS;
    snprintf(message, sizeof(message), "Black box: %s. Retrying in %lu ms.\r\n",
            reason, retry_ms);
    UARTSend(message);
    upload.last_failure = HAL_GetTick();
    upload.waiting_retry = 1;
}

void ThingsBoard_UploadRecording(FallStatus status)
{
    if (status != FALL_STATUS_SEVERE_FALL || !FallRecorder_IsFrozen()) {
        return;
    }
    if (upload.event_number != FallRecorder_EventNumber()) {
        upload.event_number = FallRecorder_EventNumber();
        upload.event_epoch_ms = 0;
        upload.next_bucket = 0;
        upload.waiting_retry = 0;
        UARTSend("Black box: 10-second window frozen. Preparing 100 ms min/max upload.\r\n");
    }
    if (upload.next_bucket >= FallRecorder_Count()) {
        return;
    }
    if (upload.waiting_retry
        && HAL_GetTick() - upload.last_failure < FALL_UPLOAD_RETRY_MS) {
        return;
    }
    upload.waiting_retry = 0;

    if (upload.event_epoch_ms == 0) {
        uint64_t epoch_ms;
        uint32_t tick_ms;
        if (WIFI_GetHostAddress(THINGSBOARD_SERVER_NAME, upload.server_ip)
                != WIFI_STATUS_OK || GetNetworkTime(&epoch_ms, &tick_ms) != 0) {
            ScheduleRetry("DNS/NTP failed");
            return;
        }
        uint32_t age_ms = tick_ms - FallRecorder_TriggerTick();
        upload.event_epoch_ms = epoch_ms - age_ms;
        UARTSend("Black box: network time ready.\r\n");
        return;
    }

    int buckets = SendBatch();
    if (buckets < 0) {
        ScheduleRetry("bucket upload failed");
        return;
    }
    upload.next_bucket += buckets;
    char message[100];
    snprintf(message, sizeof(message), "Black box: uploaded %u/%u buckets (100 ms each).\r\n",
            upload.next_bucket, FallRecorder_Count());
    UARTSend(message);
    if (upload.next_bucket == FallRecorder_Count()) {
        UARTSend("Black box min/max upload complete. Press B2 to record again.\r\n");
    }
}
#else
void ThingsBoard_UploadRecording(FallStatus status) { (void)status; }
#endif
