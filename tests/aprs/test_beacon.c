#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "aprs_core.h"
enum {ST_NO_FIX=1,ST_SET_POSITION,ST_SET_PROFILE};
static uint8_t gAprsBeacon;
static APRS_Settings gAprsSettings;
static bool gAprsGps,fix,beacon_pending;
static int32_t lat,lon;
static int state,error;
static uint32_t beacon_expires;
static bool GPS_GetPosition(int32_t *a,int32_t *b){*a=lat;*b=lon;return fix;}
static void init_once(void){}
static uint32_t now_ms(void){return 100;}
static bool tx_permitted(void){return true;}
static void send_notice(bool success){assert(!success);error=state;}
#include "aprs_beacon.inc"
static void check(const char *pos){
    APRS_Frame f;
    APRS_PacketInfo info;
    assert(build_beacon(&f)&&APRS_DecodePacket(&f,&info));
    assert(!memcmp(f.bytes+info.info_offset,pos,strlen(pos)));
}
int main(void){
    APRS_SettingsDefaults(&gAprsSettings);
    gAprsSettings.enabled=true;
    strcpy(gAprsSettings.callsign,"TA4ABC");
    gAprsSettings.symbol_table='/';
    assert(APRS_SetGpsPosition(&gAprsSettings,37775000,30516667));
    check("=3746.50N/03031.00E");
    gAprsGps=true;
    assert(!APRS_ServiceBeacon()&&error==ST_NO_FIX&&!beacon_pending);
    fix=true;lat=-12345678;lon=-98765432;
    assert(APRS_ServiceBeacon()&&beacon_pending&&beacon_expires==10100);
    check("=1220.74S/09845.93W");
    lat=89999999;lon=179999999;check("=9000.00N/18000.00E");
    lat=0;lon=0;check("=0000.00N/00000.00E");
    lon=180000001;assert(!APRS_ServiceBeacon()&&error==ST_NO_FIX);
    lon=1000000;assert(APRS_ServiceBeacon());
    fix=false;APRS_Frame f;
    assert(!build_beacon(&f)&&state==ST_NO_FIX);
    gAprsGps=false;check("=3746.50N/03031.00E");
    const unsigned intervals[]={0,30000,60000,300000,600000,1800000};
    uint32_t t=0xfffffff0;
    for(gAprsBeacon=1;gAprsBeacon<=5;gAprsBeacon++){
        beacon_pending=false;auto_beacon(t,true);
        t+=intervals[gAprsBeacon];
        auto_beacon(t-1,true);assert(!beacon_pending);
        auto_beacon(t,false);assert(!beacon_pending);
        auto_beacon(t,true);assert(beacon_pending);
        beacon_pending=false;auto_beacon(t,true);assert(!beacon_pending);
    }
    gAprsBeacon=0;auto_beacon(t,true);auto_beacon(t+2000000,true);assert(!beacon_pending);
    puts("PASS: auto beacon intervals, OFF, busy defer, tick rollover");
    puts("PASS: GPS beacon, hemispheres, degree carry, missing/lost fix, no fixed fallback");
}
