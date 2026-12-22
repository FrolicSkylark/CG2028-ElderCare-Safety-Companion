#ifndef SENSOR_PROCESSING_H
#define SENSOR_PROCESSING_H

#include <stdint.h>

/* For post-processed accel/gyro data */
typedef struct {
    float accel_mps2[3];
    float gyro_dps[3];
    float accel_rms;
    float gyro_rms;
} SensorSample;

/* EWMA Variables */
typedef struct {
    int accel_ewma_asm[3];
    int gyro_ewma_asm[3];
    int accel_ewma_c[3];
    int gyro_ewma_c[3];
} SensorProcessor;

void SensorProcessor_Process(SensorProcessor *processor,
                             const int16_t accel_raw_i16[3],
                             const float gyro_raw_float[3],
                             SensorSample *sample);

#endif /* SENSOR_PROCESSING_H */
