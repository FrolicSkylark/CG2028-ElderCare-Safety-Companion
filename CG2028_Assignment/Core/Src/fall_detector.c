#include "fall_detector.h"
#include "fall_detector_config.h"
#include <math.h>

const char *FallStatus_ToString(FallStatus status)
{
    switch (status) {
        case FALL_STATUS_NORMAL:      return "NORMAL";
        case FALL_STATUS_FALL:        return "FALL";
        case FALL_STATUS_SEVERE_FALL: return "SEVERE_FALL";
        case FALL_STATUS_INVALID:
        default:                      return "INVALID";
    }
}

/*------------------------- Fall Detection ---------------------------*/
void Evaluate_Fall_Detection(FallDetector *detector,
                             const SensorSample *sample,
                             uint32_t time_now)
{
    float RMS_Accel = sample->accel_rms;
    float RMS_Gyro = sample->gyro_rms;

    switch (detector->current_state) {
        case STATE_NORMAL: {
            detector->status = FALL_STATUS_NORMAL;

            if (RMS_Accel < FREEFALL_ACCEL_LIMIT) {
                detector->freefall_count++;

                if (detector->freefall_count >= CONSEC_FREEFALL_COUNT) {
                    detector->current_state = STATE_FREEFALL_ACTIVE;
                    detector->freefall_count = 0;
                    detector->state_timer = time_now;
                }
            } else {
                detector->freefall_count = 0; // Glitch reset
            }
            break;
        }

        case STATE_FREEFALL_ACTIVE: {
            if (RMS_Accel >= IMPACT_ACCEL_LIMIT && RMS_Gyro >= IMPACT_GYRO_LIMIT) {
                detector->current_state = STATE_POTENTIAL_FALL;
                detector->post_impact_time = time_now;
                detector->still_count = 0;
            } else if (time_now - detector->state_timer > FREEFALL_TIME_MS) {
                detector->current_state = STATE_NORMAL;
                detector->freefall_count = 0;
            }
            break;
        }

        case STATE_POTENTIAL_FALL: {
            uint32_t elapsed = time_now - detector->post_impact_time;

            if (elapsed > STABILISE_TIME_MS) {
                int is_accel_still = fabsf(RMS_Accel - GRAVITY_BASELINE) <= INACTIVITY_ACCEL;
                int is_gyro_still = RMS_Gyro <= INACTIVITY_GYRO;

                if (is_accel_still && is_gyro_still) {
                    detector->still_count++;

                    if (detector->still_count >= CONSEC_INACTIVE_COUNT) {
                        detector->current_state = STATE_FALL_CONFIRMED;
                    }
                } else {
                    // User moved / self-recovered -> reset consecutive count
                    detector->still_count = 0;
                }
            }
            break;
        }

        case STATE_FALL_CONFIRMED: {
            if (detector->status == FALL_STATUS_NORMAL) {
                detector->status = FALL_STATUS_FALL;
                detector->severe_fall_time = time_now;
            }

            int is_accel_still = fabsf(RMS_Accel - GRAVITY_BASELINE) <= INACTIVITY_ACCEL;
            int is_gyro_still = RMS_Gyro <= INACTIVITY_GYRO;

            if (is_accel_still && is_gyro_still) {
                if (time_now - detector->severe_fall_time >= SEVERE_FALL_TIME_MS) {
                    detector->current_state = STATE_SEVERE_FALL;
                }
            } else {
                detector->severe_fall_time = time_now;
            }
            break;
        }

        case STATE_SEVERE_FALL: {
            detector->status = FALL_STATUS_SEVERE_FALL;
            break;
        }
    }
}
