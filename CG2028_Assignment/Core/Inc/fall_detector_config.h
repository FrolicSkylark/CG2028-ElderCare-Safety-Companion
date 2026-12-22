#ifndef FALL_DETECTOR_CONFIG_H
#define FALL_DETECTOR_CONFIG_H

/* ============================================================
 * Section below covers the various parameters for FSM Fall Detector. Incl. :
 * 1. Fall state in typedef (now in fall_detector.h)
 * 2. Threshold values collected from experiment
 * 3. Timing window to capture various events (e.g., impact peak / inactive)
 *
 * See slides for formal walkthrough of fall detection algo
 * -- Ming
 * ============================================================ */

/* ============================================================
 * Thresholds explained:
 * 1. If < 7, means experiencing free fall
 * 2. If > 12.5, means active movement is present
 * 3. If > 16, means significant active movement is present, possibly impact / hand raise
 * 4. We also set 9.81 +/- 0.5 to be the resting accel readings
 * ============================================================ */
/* These thresholds use the original RMS calculation: sqrt(x*x + y*y + z*z). */
#define FREEFALL_ACCEL_LIMIT 7.0f     // units: m/s^2
#define GRAVITY_BASELINE 9.81f        // units: m/s^2
#define MOVEMENT_ACCEL_LIMIT 12.5f    // units: m/s^2; reserved for future classification
#define IMPACT_ACCEL_LIMIT 16.0f      // units: m/s^2
#define INACTIVITY_ACCEL 0.5f         // units: m/s^2

/* ============================================================
 * Thresholds explained:
 * 1. If b/w 0-30, gyro is inactive
 * 2. We skip [30, 150) as gyro is experiencin some movement
 * 3. [150, 300) reading means moderate turning is occuring -- potential fall candidate
 * 4. >= 300 reading means significant turning is occuring
 * ============================================================ */
#define INACTIVITY_GYRO 30.0f        // units: dps
#define MOVEMENT_GYRO_LIMIT 150.0f   // units: dps; reserved for future classification
#define IMPACT_GYRO_LIMIT 300.0f     // units: dps

/* ============================================================
 * Thresholds explained:
 * 1. We set timeout values, so we expect freefall to be less than FREEFALL_TIME_MS
 *    and also overall fall event to be within OVERALL_WINDOW_MS
 * 2. we block out STABILISE_TIME_MS after impact peak to let readings stabilise
 *    before testing for inactivity
 * 3. Near fall @ that value to temporarily show if user recently experienced near fall event
 * 4. If user remains inactive after 5s of experiencing fall, classify as severe fall
 * 5. We also measure units of consecutive freefall / inactive periods to ensure
 *    data conforms to the graphical data we've gotten
 * ============================================================ */
#define FREEFALL_TIME_MS 400          // units: ms
#define CONSEC_FREEFALL_COUNT 5
#define STABILISE_TIME_MS 400         // units: ms
#define CONSEC_INACTIVE_COUNT 25
#define OVERALL_WINDOW_MS 1500        // units: ms; retained from the original config (not used by the original FSM)
#define NEAR_FALL_TIME_MS 2000        // units: ms; reserved, near-fall logic was commented out
#define SEVERE_FALL_TIME_MS 5000      // units: ms


#endif /* FALL_DETECTOR_CONFIG_H */
