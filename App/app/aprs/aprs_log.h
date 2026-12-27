/* SPDX-License-Identifier: Apache-2.0 */
#ifndef GOGU_APRS_LOG_H
#define GOGU_APRS_LOG_H

#include "aprs_core.h"
#include <stddef.h>

#define APRS_LOG_SECTOR_SIZE 4096u
#define APRS_LOG_SLOT_SIZE 352u
#define APRS_LOG_SLOTS_PER_SECTOR (APRS_LOG_SECTOR_SIZE / APRS_LOG_SLOT_SIZE)

/* The adapter supplies a dedicated, exclusively owned sector range. Program
 * must only change NOR bits 1 -> 0; it must split writes at page boundaries
 * and report failures. Never call this from the sample interrupt. */
typedef struct {
    void *context;
    bool (*read)(void *, uint32_t address, void *data, size_t length);
    bool (*program)(void *, uint32_t address, const void *data, size_t length);
    bool (*erase)(void *, uint32_t sector_address);
    uint32_t base;
    uint16_t sectors;
} APRS_LogPort;

typedef struct {
    APRS_LogPort port;
    uint16_t slots, next, count;
    uint32_t sequence;
    bool ready;
    /* One bit per physical slot, rebuilt from CRC-checked records at open. */
    uint8_t valid[APRS_LOG_SLOTS_PER_SECTOR]; /* eight sectors */
} APRS_Log;

typedef struct {
    uint32_t sequence, uptime_seconds, frequency_khz;
    int16_t rssi_dbm;
    APRS_Frame frame;
} APRS_LogRecord;

/* Recovers committed records from a dedicated region; does not erase on open.
 * The region must have been allocated exclusively to this journal. */
bool APRS_LogOpen(APRS_Log *log, const APRS_LogPort *port);
bool APRS_LogAppend(APRS_Log *log, const APRS_Frame *frame,
                    uint32_t uptime_seconds, uint32_t frequency_khz, int16_t rssi_dbm);
/* index 0 = newest. Includes only committed, CRC-valid records. */
bool APRS_LogRead(const APRS_Log *log, uint16_t index, APRS_LogRecord *out);

#endif
