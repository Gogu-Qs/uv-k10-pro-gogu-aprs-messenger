/* SPDX-License-Identifier: Apache-2.0 */
#ifndef GOGU_APRS_WATCH_H
#define GOGU_APRS_WATCH_H

#include <stdbool.h>
#include <stdint.h>

/* Initial values for bench tuning; these do not promise uninterrupted RX.
 * The hardware adapter must supply settled-channel and modem activity signals. */
#define APRS_WATCH_MIN_DWELL_MS 150u
#define APRS_WATCH_TAIL_MS 80u
#define APRS_WATCH_MAX_DWELL_MS 4000u

typedef struct {
    uint32_t start_ms, last_activity_ms;
    bool active, had_activity;
} APRS_Watch;

typedef enum {
    APRS_WATCH_NONE, APRS_WATCH_ENTER, APRS_WATCH_HOLD, APRS_WATCH_LEAVE
} APRS_WatchAction;

/* APRS is a hidden receiver service, never a selectable A/B/C/D VFO.
 * due is supplied by the existing watch scheduler. eligible must become false
 * before PTT, VOX TX, calibration/config, conflicting overlays or voice RX.
 * While on a different RF frequency, unseen A/B voice cannot be detected.
 * channel_ready is false during RF settling, carrier/demod_activity only
 * describe the currently tuned APRS frequency.
 */
APRS_WatchAction APRS_WatchStep(APRS_Watch *watch, uint32_t now_ms,
    bool enabled, bool eligible, bool due, bool channel_ready,
    bool carrier, bool demod_activity);

#endif
