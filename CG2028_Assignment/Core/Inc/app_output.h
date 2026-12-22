#ifndef APP_OUTPUT_H
#define APP_OUTPUT_H

#include "app_config.h"
#include "fall_detector.h"

void UARTSend(const char *text);
void Output_Send(unsigned long sample_number, const SensorSample *sample,
                 FallStatus status, int is_wifi_enabled);

#ifdef USING_WIFI
int WiFi_Setup(void);
#endif

#endif /* APP_OUTPUT_H */
