/* SPDX-License-Identifier: Apache-2.0 */
#include "aprs_watch.h"

APRS_WatchAction APRS_WatchStep(APRS_Watch *w, uint32_t now,
    bool enabled, bool eligible, bool due, bool channel_ready,
    bool carrier, bool demod_activity)
{
    if (!enabled || !eligible) {
        if (!w->active) return APRS_WATCH_NONE;
        w->active = false;
        return APRS_WATCH_LEAVE;
    }
    if (!w->active) {
        if (!due) return APRS_WATCH_NONE;
        w->start_ms = w->last_activity_ms = now;
        w->active = true;
        w->had_activity = false;
        return APRS_WATCH_ENTER;
    }
    const uint32_t elapsed = now - w->start_ms;
    if (channel_ready && (carrier || demod_activity)) {
        w->last_activity_ms = now;
        w->had_activity = true;
    }
    if (elapsed < APRS_WATCH_MAX_DWELL_MS &&
        (elapsed < APRS_WATCH_MIN_DWELL_MS ||
         (w->had_activity && now - w->last_activity_ms < APRS_WATCH_TAIL_MS)))
        return APRS_WATCH_HOLD;

    w->active = false;
    return APRS_WATCH_LEAVE;
}
