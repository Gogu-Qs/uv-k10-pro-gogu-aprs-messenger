/* GPS is sampled again before a queued beacon can reach the transmitter.
 * Only the temporary copy receives live coordinates. */
static bool build_beacon(APRS_Frame *f)
{
    APRS_Settings profile = gAprsSettings;
    if(!profile.callsign[0]){state=ST_SET_PROFILE;return false;}
    if (gAprsGps) {
        int32_t lat, lon;
        if (!GPS_GetPosition(&lat,&lon) || !APRS_SetGpsPosition(&profile,lat,lon)) {
            state=ST_NO_FIX;
            return false;
        }
    }
    if (APRS_BuildBeacon(f,&profile)) return true;
    state=ST_SET_POSITION;
    return false;
}

bool APRS_ServiceBeacon(void)
{
    init_once();APRS_Frame f;
    if(!tx_permitted()){send_notice(false);return false;}
    if(!build_beacon(&f)){beacon_pending=false;send_notice(false);return false;}
    beacon_pending=true;beacon_expires=now_ms()+10000u;return true;
}

/* Schedule on the system tick. A sleeping or busy radio may defer one
 * interval, never accumulate a burst. All actual TX checks stay shared. */
static void auto_beacon(uint32_t now, bool ready)
{
    static const uint8_t half_minutes[] = {0,1,2,10,20,60};
    static uint8_t active;
    static uint32_t next;
    uint8_t selected = gAprsSettings.enabled ? gAprsBeacon : 0;
    if (selected != active || (active && ready && (int32_t)(now-next)>=0)) {
        if (selected == active && !beacon_pending) APRS_ServiceBeacon();
        active = selected;
        next = now + 30000u * half_minutes[selected];
    }
}
