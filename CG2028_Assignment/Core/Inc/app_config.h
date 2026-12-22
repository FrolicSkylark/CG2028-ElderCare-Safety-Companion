#ifndef APP_CONFIG_H
#define APP_CONFIG_H

// Output & Peripheral settings [0 = Disable, 1 = Enable]
#ifndef USING_UART
#define USING_UART 1
#endif
#ifndef USING_PACKET_SENDER
#define USING_PACKET_SENDER 0
#endif
#ifndef USING_IOT_SERVER
#define USING_IOT_SERVER 0
#endif
#ifndef USING_OLED
#define USING_OLED 0
#endif
#ifndef USING_BUZZER
#define USING_BUZZER 0
#endif

/* EWMA configuration */
/* These are the later values from your original file. */
#define EWMA_ALPHA_ACCEL_PERCENT 40
#define EWMA_ALPHA_GYRO_PERCENT 25

/* LED & Sampling timing */
#define DATA_SAMPLING_FAST_MS 20
#define DATA_SAMPLING_SLOW_MS 200
#define NORMAL_LED_DELAY_MS 1000
#define FALL_LED_DELAY_MS 150

/* Communication buffers */
#define MAX_LENGTH 400
#define WIFI_READ_TIMEOUT 10000
#define WIFI_WRITE_TIMEOUT 10000

#if (USING_PACKET_SENDER || USING_IOT_SERVER)
#define USING_WIFI // Enables wifi only if u using it
#endif

/* OLED Config */
#define NEXT_OF_KIN_PHONE "0000 0000"

#endif /* APP_CONFIG_H */
