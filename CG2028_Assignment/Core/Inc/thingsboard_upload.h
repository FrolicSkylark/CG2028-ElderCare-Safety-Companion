#ifndef THINGSBOARD_UPLOAD_H
#define THINGSBOARD_UPLOAD_H

#include "fall_detector.h"

/* Uses spare Wi-Fi socket 3. Network time is requested only after a severe fall. */
#define FALL_NTP_SERVER "time.cloudflare.com"
#define FALL_NTP_CONNECTION 3
#define FALL_NETWORK_TIMEOUT_MS 2000
#define FALL_UPLOAD_RETRY_MS 2000

/* One time lookup or one small batch of 100 ms buckets per call. Blocking driver. */
void ThingsBoard_UploadRecording(FallStatus status);

#endif
