#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>

static uint8_t sector[4096];
static unsigned writes, erases;
static uint32_t tick;
static struct { bool enabled, fresh, timeValid; int32_t lat, lon; int16_t alt; unsigned state; } gGps;
static uint32_t SCHEDULER_GetTick10ms(void) { return tick; }
static bool GPS_FixIsRecent(void) { return gGps.fresh; }
static void PY25Q16_ReadBuffer(unsigned a, void *p, unsigned n) {
    assert(a >= 0xd0000 && a+n <= 0xd1000);
    memcpy(p, sector+(a-0xd0000), n);
}
static void PY25Q16_WriteBuffer(unsigned a, const void *p, unsigned n, bool append) {
    assert(!append && a >= 0xd0000 && a+n <= 0xd1000);
    for (unsigned i=0; i<n; i++) assert(sector[a-0xd0000+i]==255);
    memcpy(sector+(a-0xd0000), p, n);
    writes++;
}
static void PY25Q16_SectorErase(unsigned a) {
    assert(a==0xd0000);
    memset(sector, 255, sizeof sector);
    erases++;
}
#include "driver/crc.h"
#define ARRAY_SIZE(a) (sizeof(a)/sizeof(*(a)))
static unsigned gpsBauds[3], gpsBaudIdx;
static bool gpsConfigured;
static uint32_t utc_seconds=1609459200u-1451606400u;
static uint32_t gps_epoch(void) { return utc_seconds+1451606400u; }
#include "../../App/app/gps_last.inc"
#include "../../App/app/gps_aid.inc"

#define FW_ASSET
#define FW_ASSETS_COPY(p,s) memcpy(p,s,sizeof(s))
#define GPS_STATE_FIX 3
#define GPS_FIX_MAX_AGE_10MS 300
static bool gpsSky, gpsHwRunning=true, gpsSerialBorrowed, gpsSink, gpsSinkLen;
static uint8_t gpsDma[512], tx[128];
static char gpsLine[84];
static unsigned gpsLastPoll10ms,gpsReadPos,gpsLineLen,pos,count;
static unsigned GPS_DmaWritePos(void){return pos;}
static void GPS_ParseLine(void){}
#define LL_USART_TransmitData8(port,b) (tx[count++]=(b))
#define LL_USART_DisableIT_TXE(port) ((void)0)
#define LL_USART_EnableIT_TXE(port) ((void)0)
#include "uart.inc"

static void drain(unsigned expected) {
    count=0;
    while(gpsRemaining) USART1_IRQHandler();
    assert(count==expected);
}
static void boot(void) {
    gpsSlot=0;
    memset(&lastGps,0,sizeof lastGps);
    gpsBaudIdx=0;
    gps_last_load();
}
int main(void) {
    memset(sector, 255, sizeof sector);
    boot();
    assert(!gpsSlot && !lastGps.utc);
    uint32_t legacy[]={0x47505331u,123,345};
    memcpy(sector, legacy, 12);
    boot();
    assert(gpsSlot==1 && !lastGps.utc);
    tick=UINT32_MAX-50;
    gGps.enabled=true;
    gpsBaudIdx=1;
    gps_save_position();
    assert(!writes);
    gpsConfigured=true;
    gps_save_position();
    boot();
    assert(writes==1 && gpsBaudIdx==1 && !lastGps.utc);
    gGps.fresh=true;
    gGps.lat=-41200000;
    gGps.alt=117;
    gps_save_position();
    assert(writes==2);
    tick+=59999;
    gGps.lon=29200000;
    gps_save_position();
    assert(writes==2);
    tick++;
    gps_save_position();
    boot();
    assert(writes==3 && gpsSlot==4 && lastGps.lon==29200000);
    tick+=60000;
    gGps.lat++;
    gGps.enabled=false;
    gps_save_position();
    gGps.enabled=true;
    gGps.fresh=false;
    gps_save_position();
    assert(writes==3);
    gGps.fresh=true;
    gps_save_position();
    assert(writes==4);
    sector[4*16+15]^=1;
    boot();
    assert(gpsSlot==5 && lastGps.lat==-41200000);
    for (int i=5;i<=256;i++) {
        tick+=60000;
        gGps.lon++;
        gps_save_position();
        boot();
        assert(gpsSlot==i%256+1 && lastGps.lon==gGps.lon);
    }
    assert(erases==1);
    puts("PASS GPS interval, rollover, stale/off, baud, legacy, torn record, sector rotation");
    gpsLastPoll10ms=tick;
    GPS_Poll(); drain(10);
    assert(!memcmp(tx,"\xba\xce\0\0\6\7\0\0\6\7",10));
    uint32_t reply[14]={0xceba0000,0x0706002c};
    reply[5]=3<<8;
    reply[13]=reply[1]+reply[5];
    memcpy(gpsDma,(char*)reply+2,54);
    pos=10; GPS_Poll(); pos=54; GPS_Poll();
    assert(gpsStage==SET_FILTER);
    GPS_Poll(); drain(28);
    assert(!memcmp(tx,"$PCAS03,1,0,0,0,1,0,0,0*02\r\n",28));
    GPS_Poll(); drain(0);
    gGps.timeValid=true;
    GPS_Poll(); drain(66);
    assert(!memcmp(tx,"\xba\xce\x38\0\x0b\1",6));
    double coordinates[4]; memcpy(coordinates,tx+6,32);
    assert(coordinates[0]<-41.19 && coordinates[0]>-41.21);
    assert(coordinates[1]>29.19 && coordinates[1]<29.21);
    assert(coordinates[2]==117 && coordinates[3]==432018);
    assert(tx[61]==0x23 && (aid[15]&65535)==2138);
    uint32_t sum=0, w;
    for(unsigned k=2;k<62;k+=4){memcpy(&w,tx+k,4);sum+=w;}
    memcpy(&w,tx+62,4);assert(w==sum);
    gps_build_aid(lastGps.utc+86401);
    assert(aid[15]>>24==2 && !aid[3] && !aid[5] && !aid[7]);
    gpsStage=QUERY_NAV; GPS_Poll(); drain(10);
    navWait=0; GPS_Poll(); drain(14);
    assert(!memcmp(tx,"$PCAS04,3*1A\r\n",14));
    puts("PASS CFG-NAVX, fallback, RTC wait, AID-INI packet, GPS week, UTC and expired fix");
}
