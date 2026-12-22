#ifndef FALL_RECORDER_H
#define FALL_RECORDER_H

#include "app_config.h"
#include "fall_detector.h"
#include <stddef.h>

#define FALL_RECORD_WINDOW_MS 10000
#define FALL_BUCKET_MS 100
#define FALL_BUCKET_COUNT (FALL_RECORD_WINDOW_MS / FALL_BUCKET_MS)
/* Temporary history allows the final ten-second window to end at the trigger. */
#define FALL_RECORD_CAPACITY (FALL_RECORD_WINDOW_MS / DATA_SAMPLING_FAST_MS + 2)
/* Maximum buckets per HTTP request; formatting also respects the byte buffer. */
#define FALL_UPLOAD_BATCH_SIZE 10

void FallRecorder_UpdateStatus(FallStatus status);
void FallRecorder_Record(unsigned long sample_number, const SensorSample *sample,
                         FallStatus status, uint32_t time_ms);
int FallRecorder_IsFrozen(void);
unsigned int FallRecorder_Count(void);
uint32_t FallRecorder_EventNumber(void);
uint32_t FallRecorder_TriggerTick(void);
/* One JSON object per nonempty 100 ms bucket, containing all four extrema. */
/* Returns buckets formatted, or -1 if even one bucket cannot fit. */
int FallRecorder_FormatBatch(unsigned int first, uint64_t event_epoch_ms,
                             char *json, size_t size);

#endif
