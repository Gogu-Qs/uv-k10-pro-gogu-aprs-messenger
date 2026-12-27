/* A 4 KiB journal. Timestamp zero means baud only. An old GPS1 record
 * has no trustworthy date, so it is never used for start-up assistance. */
#define GPS_LAST_ADDR 0xD0000u
#define GPS_SAVE_INTERVAL_10MS 60000u
typedef struct {
    uint32_t utc;
    int32_t lat, lon;
    int16_t alt;
    uint8_t baud, check;
} gps_last_t;
static gps_last_t lastGps;
static unsigned gpsSlot;

static uint8_t gps_check(void)
{
    return CRC_Calculate(&lastGps, sizeof(lastGps)-1);
}

static void gps_last_load(void)
{
    unsigned hi = 4096 / sizeof(lastGps);
    while (gpsSlot < hi) {
        unsigned mid = (gpsSlot + hi) / 2;
        PY25Q16_ReadBuffer(GPS_LAST_ADDR + mid * sizeof(lastGps), &lastGps, sizeof(lastGps));
        if (lastGps.utc == UINT32_MAX) hi = mid;
        else gpsSlot = mid + 1;
    }
    while (hi) {
        PY25Q16_ReadBuffer(GPS_LAST_ADDR + --hi * sizeof(lastGps), &lastGps, sizeof(lastGps));
        if (lastGps.baud < ARRAY_SIZE(gpsBauds) && lastGps.check == gps_check()) {
            gpsBaudIdx = lastGps.baud;
            return;
        }
    }
    memset(&lastGps, 0, sizeof(lastGps));
}

static void gps_save_position(void)
{
    static bool saved;
    static uint32_t previous;
    uint32_t now = SCHEDULER_GetTick10ms();
    if (!gGps.enabled || !gpsConfigured) return;
    if (GPS_FixIsRecent() && (!saved || now - previous >= GPS_SAVE_INTERVAL_10MS)) {
        lastGps.utc = gps_epoch();
        lastGps.lat = gGps.lat;
        lastGps.lon = gGps.lon;
        lastGps.alt = gGps.alt;
        previous = now;
        saved = true;
    } else if (lastGps.baud == gpsBaudIdx) return;
    lastGps.baud = gpsBaudIdx;
    lastGps.check = gps_check();
    if (gpsSlot == 4096 / sizeof(lastGps)) {
        PY25Q16_SectorErase(GPS_LAST_ADDR);
        gpsSlot = 0;
    }
    PY25Q16_WriteBuffer(GPS_LAST_ADDR + gpsSlot++ * sizeof(lastGps), &lastGps, sizeof(lastGps), false);
}
