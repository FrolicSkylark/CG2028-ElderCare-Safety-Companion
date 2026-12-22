#ifndef FALL_DETECTOR_H
#define FALL_DETECTOR_H

#include "sensor_processing.h"
#include <stdint.h>

/* Actual fall status used by the output, LED and OLED. */
typedef enum {
    FALL_STATUS_INVALID = 0,
    FALL_STATUS_NORMAL = 1,
    FALL_STATUS_FALL = 2,
    FALL_STATUS_SEVERE_FALL = 3
} FallStatus;

/* Original internal fall detection states. */
typedef enum {
    STATE_NORMAL = 0,
    STATE_FREEFALL_ACTIVE,
    STATE_POTENTIAL_FALL,
    STATE_FALL_CONFIRMED,
    STATE_SEVERE_FALL
} Fall_State;

typedef struct {
    Fall_State current_state;
    volatile FallStatus status;
    uint32_t freefall_count;
    uint32_t still_count;
    uint32_t state_timer;
    uint32_t post_impact_time;
    uint32_t severe_fall_time;
} FallDetector;

void Evaluate_Fall_Detection(FallDetector *detector, const SensorSample *sample, uint32_t time_now);
const char *FallStatus_ToString(FallStatus status);

#endif /* FALL_DETECTOR_H */
