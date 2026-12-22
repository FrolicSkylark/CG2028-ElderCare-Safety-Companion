#include "fall_recorder.h"
#include <stdio.h>

typedef struct {
    uint32_t time_ms;
    float accel_rms;
    float gyro_rms;
} FallRecord;

typedef struct {
    float accel_min;
    float accel_max;
    float gyro_min;
    float gyro_max;
    int has_samples;
} FallBucket;

/* Keep enough history to align all 100 ms buckets to the severe-fall trigger. */
/* Only bucket extrema are uploaded; the individual readings stay in RAM. */
static struct {
    FallRecord records[FALL_RECORD_CAPACITY];
    FallBucket buckets[FALL_BUCKET_COUNT];
    unsigned int next;
    unsigned int count;
    unsigned int bucket_count;
    int frozen;
    uint32_t event_number;
    uint32_t trigger_tick;
} recorder;

static void FormatEpoch(uint64_t epoch_ms, char *text, size_t size)
{
    /* nano printf does not require 64-bit integer formatting with this split. */
    unsigned long seconds = epoch_ms / 1000;
    unsigned long milliseconds = epoch_ms % 1000;
    snprintf(text, size, "%lu%03lu", seconds, milliseconds);
}

static void FreezeBuckets(void)
{
    for (unsigned int i = 0; i < FALL_BUCKET_COUNT; i++) {
        recorder.buckets[i].has_samples = 0;
    }
    recorder.bucket_count = 0;
    unsigned int oldest = (recorder.next + FALL_RECORD_CAPACITY - recorder.count)
                          % FALL_RECORD_CAPACITY;

    for (unsigned int i = 0; i < recorder.count; i++) {
        const FallRecord *record = &recorder.records[(oldest + i) % FALL_RECORD_CAPACITY];
        uint32_t age_ms = recorder.trigger_tick - record->time_ms;
        /* Window: (trigger - 10000 ms, trigger], including the trigger sample. */
        if (age_ms >= FALL_RECORD_WINDOW_MS) {
            continue;
        }
        unsigned int index = FALL_BUCKET_COUNT - 1 - age_ms / FALL_BUCKET_MS;
        FallBucket *bucket = &recorder.buckets[index];
        if (!bucket->has_samples) {
            bucket->accel_min = record->accel_rms;
            bucket->accel_max = record->accel_rms;
            bucket->gyro_min = record->gyro_rms;
            bucket->gyro_max = record->gyro_rms;
            bucket->has_samples = 1;
            recorder.bucket_count++;
        } else {
            if (record->accel_rms < bucket->accel_min) bucket->accel_min = record->accel_rms;
            if (record->accel_rms > bucket->accel_max) bucket->accel_max = record->accel_rms;
            if (record->gyro_rms < bucket->gyro_min) bucket->gyro_min = record->gyro_rms;
            if (record->gyro_rms > bucket->gyro_max) bucket->gyro_max = record->gyro_rms;
        }
    }
    recorder.frozen = 1;
    recorder.event_number++;
}

void FallRecorder_UpdateStatus(FallStatus status)
{
    /* B2 returns the detector to NORMAL: discard the old event and rearm. */
    if (status == FALL_STATUS_NORMAL && recorder.frozen) {
        recorder.next = 0;
        recorder.count = 0;
        recorder.bucket_count = 0;
        recorder.frozen = 0;
    }
}

void FallRecorder_Record(unsigned long sample_number, const SensorSample *sample,
                         FallStatus status, uint32_t time_ms)
{
    /* Retain main.c's existing call signature; bucket uploads need no sample ID. */
    (void)sample_number;
    if (recorder.frozen) {
        return;
    }

    /* Refresh the rolling history by elapsed time, including after sampling gaps. */
    while (recorder.count > 0) {
        unsigned int oldest = (recorder.next + FALL_RECORD_CAPACITY - recorder.count)
                              % FALL_RECORD_CAPACITY;
        if (time_ms - recorder.records[oldest].time_ms < FALL_RECORD_WINDOW_MS) {
            break;
        }
        recorder.count--;
    }

    FallRecord *record = &recorder.records[recorder.next];
    record->time_ms = time_ms;
    record->accel_rms = sample->accel_rms;
    record->gyro_rms = sample->gyro_rms;
    recorder.next = (recorder.next + 1) % FALL_RECORD_CAPACITY;
    if (recorder.count < FALL_RECORD_CAPACITY) {
        recorder.count++;
    }

    /* Include the severe-fall reading, then group the latest ten seconds. */
    if (status == FALL_STATUS_SEVERE_FALL) {
        recorder.trigger_tick = time_ms;
        FreezeBuckets();
    }
}

int FallRecorder_IsFrozen(void) { return recorder.frozen; }
unsigned int FallRecorder_Count(void) { return recorder.bucket_count; }
uint32_t FallRecorder_EventNumber(void) { return recorder.event_number; }
uint32_t FallRecorder_TriggerTick(void) { return recorder.trigger_tick; }

int FallRecorder_FormatBatch(unsigned int first, uint64_t event_epoch_ms,
                             char *json, size_t size)
{
    if (!recorder.frozen || first >= recorder.bucket_count || size < 3) {
        return -1;
    }
    char event_text[24];
    FormatEpoch(event_epoch_ms, event_text, sizeof(event_text));
    size_t used = 1;
    json[0] = '[';
    unsigned int skipped = 0;
    int written = 0;

    for (unsigned int i = 0; i < FALL_BUCKET_COUNT && written < FALL_UPLOAD_BATCH_SIZE; i++) {
        const FallBucket *bucket = &recorder.buckets[i];
        if (!bucket->has_samples) {
            continue; // Do not invent zero readings for intervals with no samples.
        }
        if (skipped < first) {
            skipped++;
            continue;
        }
        uint32_t before_fall_ms = (FALL_BUCKET_COUNT - 1 - i) * FALL_BUCKET_MS;
        char timestamp_text[24];
        /* All four values share their bucket's END timestamp, 100 ms apart. */
        FormatEpoch(event_epoch_ms - before_fall_ms, timestamp_text, sizeof(timestamp_text));
        int length = snprintf(json + used, size - used,
                "%s{\"ts\":%s,\"values\":{\"accel_min\":%.3f,\"accel_max\":%.3f,"
                "\"gyro_min\":%.3f,\"gyro_max\":%.3f,\"event_id\":%s}}",
                written ? "," : "", timestamp_text,
                bucket->accel_min, bucket->accel_max, bucket->gyro_min, bucket->gyro_max,
                event_text);
        if (length < 0) {
            return -1;
        }
        size_t needed = length;
        if (needed + 2 >= size - used) {
            if (written == 0) {
                return -1;
            }
            break; // Finish this request before exceeding the Wi-Fi byte limit.
        }
        used += needed;
        written++;
    }
    json[used++] = ']';
    json[used] = '\0';
    return written;
}
