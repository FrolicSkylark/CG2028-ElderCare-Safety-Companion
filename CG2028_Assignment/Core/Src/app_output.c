#include "main.h"
#include "app_output.h"
#include "thingsboard_upload.h"
#include <stdio.h>
#include <string.h>

#ifdef USING_WIFI
#include "wifi.h"
#include "network_config.h"
#endif

extern UART_HandleTypeDef huart1;

/*---------------------------- UART Send -------------------------------------*/
void UARTSend(const char *text)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)text, strlen(text), HAL_MAX_DELAY);
}

/*---------------------------- WiFi Setup ------------------------------------*/
#ifdef USING_WIFI
int WiFi_Setup(void)
{
    WIFI_Status_t wifi_status;

    // Initialize WiFi module
    wifi_status = WIFI_Init();
    if (wifi_status != WIFI_STATUS_OK) {
        UARTSend("WiFi cannot be initialized!\r\n");
        return -1;
    }

    //  Connect to WiFi network
    wifi_status = WIFI_Connect(WIFI_SSID, WIFI_PASSWORD, WIFI_ECN_WPA2_PSK);
    if (wifi_status != WIFI_STATUS_OK) {
        UARTSend("WiFi cannot be connected!\r\n");
        return -1;
    }

// ThingsBoard connects only when a frozen recording is uploaded.


#if USING_PACKET_SENDER
    uint8_t packetsender_ipaddr[4] = PACKETSENDER_IP_ADDRESS;

    // Open TCP connection 2 to Packet Sender
    // ipaddr contains the laptop IP address
    wifi_status = WIFI_OpenClientConnection(
        PACKETSENDER_CONNECTION, WIFI_TCP_PROTOCOL, "packetsender",
        packetsender_ipaddr, DEST_PORT_PACKETSENDER, SOURCE_PORT_PACKETSENDER);
    if (wifi_status != WIFI_STATUS_OK) {
        UARTSend("Cannot open TCP connection to Packetsender!\r\n");
        return -1;
    }
#endif
    return 0;
}
#endif

/*---------------------------- Output Send ----------------------------------*/
void Output_Send(unsigned long sample_number, const SensorSample *sample,
                 FallStatus status, int is_wifi_enabled)
{
    // Different format used:
    // Readable format for UART & PacketSender
    // JSON Format for Thingsboard

#if (USING_UART || USING_PACKET_SENDER)
    char buffer[MAX_LENGTH];
    snprintf(buffer, sizeof(buffer),
        "Sample %lu\r\n"
        "Accel RMS [m/s^2]: %.3f\r\n"
        "Gyro RMS [dps]: %.3f\r\n"
        "Fall State: %s\r\n\n",
        sample_number, sample->accel_rms, sample->gyro_rms,
        FallStatus_ToString(status));
#endif

#if USING_UART
    UARTSend(buffer);
#endif

    if (is_wifi_enabled == 0) {
        return; // Early return if Wifi Setup Failed
    }

#if USING_PACKET_SENDER
    uint16_t data_length = 0;
    WIFI_Status_t wifi_status = WIFI_SendData(
        PACKETSENDER_CONNECTION, (uint8_t *)buffer, strlen(buffer),
        &data_length, WIFI_WRITE_TIMEOUT);
    if (wifi_status != WIFI_STATUS_OK) {
        UARTSend("Packet Sender WiFi send failed.\r\n");
    }
#endif

#if USING_IOT_SERVER
    // Send one batch of the frozen recording after a severe fall.
    ThingsBoard_UploadRecording(status);
#endif
}
