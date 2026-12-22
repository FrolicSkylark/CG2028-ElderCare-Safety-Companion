#include "sensor_processing.h"
#include "app_config.h"
#include "app_output.h"
#include <math.h>

// EWMA functions
extern int ewma_filter(int new_data, int old_output, int alpha_percent);
static int ewma_filter_C(int new_data, int old_output, int alpha_percent);

/*------------------ Run sensors here & handle EWMA .asm processing ------------------*/
void SensorProcessor_Process(SensorProcessor *processor,
                             const int16_t accel_raw_i16[3],
                             const float gyro_raw_float[3],
                             SensorSample *sample)
{
    for (int axis = 0; axis < 3; axis++) {
        /*  Convert gyro float values to integer values. */
        int gyro_raw_int = (int)gyro_raw_float[axis];

        /* Assembly EWMA - accelerometer */
        processor->accel_ewma_asm[axis] = ewma_filter(
            accel_raw_i16[axis], processor->accel_ewma_asm[axis],
            EWMA_ALPHA_ACCEL_PERCENT);

        /*  Assembly EWMA - gyroscope */
        processor->gyro_ewma_asm[axis] = ewma_filter(
            gyro_raw_int, processor->gyro_ewma_asm[axis],
            EWMA_ALPHA_GYRO_PERCENT);

        /*  C EWMA - accelerometer */
        processor->accel_ewma_c[axis] = ewma_filter_C(
            accel_raw_i16[axis], processor->accel_ewma_c[axis],
            EWMA_ALPHA_ACCEL_PERCENT);

        /*  C EWMA - gyroscope */
        processor->gyro_ewma_c[axis] = ewma_filter_C(
            gyro_raw_int, processor->gyro_ewma_c[axis],
            EWMA_ALPHA_GYRO_PERCENT);
    }

    /*------------------------- Unit Conversion --------------------------*/
    for (int axis = 0; axis < 3; axis++) {
        /* Accelerometer: Convert from mg to m/s^2. */
        sample->accel_mps2[axis] = processor->accel_ewma_asm[axis] * (9.80665f / 1000.0f);

        /* Gyroscope: Convert from mdps to dps. */
        sample->gyro_dps[axis] = processor->gyro_ewma_asm[axis] / 1000.0f;
    }

    /*------------------------- EWMA Verification ------------------------*/
    if (processor->accel_ewma_asm[0] != processor->accel_ewma_c[0] ||
        processor->accel_ewma_asm[1] != processor->accel_ewma_c[1] ||
        processor->accel_ewma_asm[2] != processor->accel_ewma_c[2] ||
        processor->gyro_ewma_asm[0] != processor->gyro_ewma_c[0] ||
        processor->gyro_ewma_asm[1] != processor->gyro_ewma_c[1] ||
        processor->gyro_ewma_asm[2] != processor->gyro_ewma_c[2]) {
        UARTSend("Warning! Assembly and C EWMA outputs do not match\r\n");
    }

    // 2. Calculate the respective RMS values for Accel & Gyros
    // Keep the original calculation and RMS labels (the formula is vector magnitude).
    sample->accel_rms = sqrtf(
        sample->accel_mps2[0] * sample->accel_mps2[0] +
        sample->accel_mps2[1] * sample->accel_mps2[1] +
        sample->accel_mps2[2] * sample->accel_mps2[2]);

    sample->gyro_rms = sqrtf(
        sample->gyro_dps[0] * sample->gyro_dps[0] +
        sample->gyro_dps[1] * sample->gyro_dps[1] +
        sample->gyro_dps[2] * sample->gyro_dps[2]);
}

/*---------------------------- C EWMA ----------------------------------------*/
static int ewma_filter_C(int new_data, int old_output, int alpha_percent)
{
    int numerator = alpha_percent * new_data + (100 - alpha_percent) * old_output;
    return numerator / 100;
}
