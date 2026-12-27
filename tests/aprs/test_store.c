#include "app/aprs/aprs_store.h"
#include "gogufw_storage.h"
#include "driver/crc.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint32_t host_tick;
uint32_t LocalStamp(void){return (host_tick==1439*6000?(4001u<<16):0u)+host_tick/6000+1;}
uint32_t SCHEDULER_GetTick10ms(void){return host_tick;}
int32_t RX_freq_check(uint32_t f){return f<1800000u||f>99999900u;}
static uint8_t flash[GOGU_APRS_LOG_END-GOGU_APRS_VAULT_BASE];
static uint32_t writes, erases, fail_at;
static uint32_t offset(uint32_t addr,uint32_t n){assert(addr>=GOGU_APRS_VAULT_BASE&&addr<=GOGU_APRS_LOG_END&&n<=GOGU_APRS_LOG_END-addr);return addr-GOGU_APRS_VAULT_BASE;}
void PY25Q16_ReadBufferSafe(uint32_t a,void *b,uint32_t n){memcpy(b,flash+offset(a,n),n);}
void PY25Q16_WriteBuffer(uint32_t a,const void *b,uint32_t n,bool append){(void)append;uint8_t *p=flash+offset(a,n);if(++writes==fail_at)return;for(uint32_t i=0;i<n;i++){uint8_t x=((const uint8_t*)b)[i];assert((p[i]&x)==x);p[i]&=x;}}
void PY25Q16_SectorErase(uint32_t a){assert(a%4096==0);erases++;memset(flash+offset(a,4096),0xff,4096);}
extern void APRS_StoreTestReboot(void);

/* Exercise the exact resident receive policy against the NOR simulator. */
#include "../../App/apps/aprsmsg/aprsmsg_frame.h"
static bool unread,beep_pending,tx_pending,gUpdateDisplay,gUpdateStatus,preview_light,gSchedulePowerSave,main_idle;
static uint32_t led_start,beep_due,voice_until,ack_due,ack_expires,notice_until;
static uint16_t gBatterySaveCountdown_10ms;
static uint8_t state,failure_reason;
enum {ST_REJ=1,ST_PREVIEW};
static char ack_peer[10],ack_id[6],tx_peer[10],tx_id[6];
static struct {uint8_t BACKLIGHT_MAX;} gEeprom={10};
static bool due(uint32_t n,uint32_t t){return (int32_t)(n-t)>=0;}
static bool preview_idle(void){return main_idle;}
static void send_notice(bool ok){(void)ok;}
static void BACKLIGHT_SetBrightness(uint8_t value){assert(value==10);}
#include "app/aprs/aprs_receive.inc"

static void test_receive(void)
{
    for(unsigned mode=0;mode<4;mode++){
        memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();APRS_StoreInit();
        strcpy(gAprsSettings.callsign,"TA4CCG");gAprsSettings.ssid=6;gAprsSettings.enabled=true;
        gAprsSettings.filter=APRS_FILTER_V2|APRS_PREVIEW_BIT|APRS_PREVIEW_LIGHT|
            (mode&1?APRS_FILTER_BIT(APRS_PACKET_MESSAGE):0)|
            (mode&2?APRS_FILTER_BIT(APRS_PACKET_PRIVATE_MESSAGE):0);
        unread=beep_pending=preview_light=gUpdateStatus=gUpdateDisplay=false;
        ack_expires=ack_due=notice_until=0;main_idle=true;
        APRS_Frame f;uint32_t w=writes,e=erases;
        assert(APRS_BuildSms(&f,"TA1ABC-7",APRS_PATH_DIRECT,"TA4CCG-5","wrong SSID","1"));
        accept(&f,-90,1000);
        assert(APRS_PacketLogCount()==(mode&1?1:0));
        assert(!APRS_StoreUnread()&&!unread&&!beep_pending);
        if(!(mode&1))assert(w==writes&&e==erases&&!notice_until);
        w=writes;e=erases;
        assert(APRS_BuildSms(&f,"TA1ABC-7",APRS_PATH_DIRECT,"TA4CCG-6","private text","2"));
        accept(&f,-90,2000);
        assert(APRS_PacketLogCount()==((mode&1)!=0)+((mode&2)!=0));
        assert(APRS_StoreCount(APRS_INBOX)==(mode&2?1:0));
        assert(APRS_StoreUnread()==((mode&2)!=0)&&unread==((mode&2)!=0)&&beep_pending==((mode&2)!=0));
        if(mode&2){assert(gUpdateStatus&&notice_until==10000&&gBatterySaveCountdown_10ms==810u&&!gSchedulePowerSave&&preview_light&&ack_expires);}
        else assert(w==writes&&e==erases&&!ack_expires);

        // No preview outside idle main display, even if a packet is allowed.
        main_idle=false;notice_until=0;w=writes;e=erases;
        uint8_t *end=ax25_ui_header(f.bytes,"TA0GAT",1);
        const char *inner="}TA3DEF-4>APRS,TCPIP*::TA4CCG-6 :Third party{3";
        memcpy(end,inner,strlen(inner));f.length=ax25_finish(f.bytes,end+strlen(inner));
        accept(&f,-90,3000);
        assert(!notice_until&&APRS_StoreCount(APRS_INBOX)==(mode&2?2:0));
        if(!(mode&2))assert(w==writes&&e==erases);
        w=writes;e=erases;
        end=ax25_ui_header(f.bytes,"TA1ABC",7);
        const char *position="!3746.50N/03031.00E[Position";
        memcpy(end,position,strlen(position));f.length=ax25_finish(f.bytes,end+strlen(position));
        accept(&f,-90,4000);
        assert(w==writes&&e==erases); // Position OFF
        APRS_StoreTestReboot();APRS_StoreInit();
        assert(APRS_StoreUnread()==((mode&2)!=0));
    }
    // A matching delivery receipt still updates Sent when all RX filters are off,
    // but is not retained as an incoming packet or preview.
    memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();APRS_StoreInit();
    gAprsSettings.enabled=true;strcpy(gAprsSettings.callsign,"TA4CCG");gAprsSettings.ssid=6;
    gAprsSettings.filter=APRS_FILTER_V2|APRS_PREVIEW_BIT;
    APRS_Message pending={.status=APRS_PENDING};strcpy(pending.id,"99");strcpy(pending.peer,"TA1ABC-7");strcpy(pending.text,"test");
    assert(APRS_StoreAdd(APRS_SENT,&pending));strcpy(tx_peer,pending.peer);strcpy(tx_id,pending.id);tx_pending=true;
    APRS_Frame ack;assert(APRS_BuildAck(&ack,"TA1ABC-7",APRS_PATH_DIRECT,"TA4CCG-6","99"));
    notice_until=0;accept(&ack,-90,5000);
    assert(!tx_pending&&!notice_until&&APRS_PacketLogCount()==0&&APRS_StoreCount(APRS_INBOX)==0);
    assert(APRS_StoreGet(APRS_SENT,0,&pending)&&pending.status==APRS_ACKED);
    memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();APRS_StoreInit();
    gAprsSettings.filter=APRS_PREVIEW_BIT; // a v0.1.6 profile with Message OFF
    assert(APRS_StoreProfile());APRS_StoreTestReboot();APRS_StoreInit();
    assert(gAprsSettings.filter==(APRS_FILTER_V2|APRS_PREVIEW_BIT|APRS_FILTER_BIT(APRS_PACKET_PRIVATE_MESSAGE)));
    gAprsSettings.filter=APRS_FILTER_V2|APRS_PREVIEW_BIT;
    assert(APRS_StoreProfile());APRS_StoreTestReboot();APRS_StoreInit();
    assert(gAprsSettings.filter==(APRS_FILTER_V2|APRS_PREVIEW_BIT));
    puts("PASS: all four message/private combinations, exact SSID, iGate, no flash writes/erases for rejected packets, unread+beep survive preview, idle-only trigger, legacy filter migration");
}

/* New independent filter bits must not change the older bit positions or
   cause rejected packet traffic to write or erase external flash. */
static void test_position_filters(void){
    const char *payloads[]={
        "!3746.50N/03031.00E[Position",
        "'abcdefg/",
        "$GPRMC,120000,A,3746.50,N,03031.00,E",
        "unknown packet",
    };
    const APRS_PacketType types[]={APRS_PACKET_POSITION,APRS_PACKET_MICE,APRS_PACKET_NMEA,APRS_PACKET_OTHER};
    for(unsigned mode=0;mode<16;mode++){
        memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();assert(APRS_StoreInit());
        gAprsSettings.enabled=true;
        gAprsSettings.filter=APRS_FILTER_V2|APRS_PREVIEW_BIT;
        for(unsigned i=0;i<4;i++)if(mode&(1u<<i))gAprsSettings.filter|=APRS_FILTER_BIT(types[i]);
        assert(APRS_StoreProfile());APRS_StoreTestReboot();assert(APRS_StoreInit());
        main_idle=false;notice_until=0;unsigned added=0;
        for(unsigned i=0;i<4;i++){
            APRS_Frame f;uint8_t *p=ax25_ui_header(f.bytes,"TA1ABC",7);
            memcpy(p,payloads[i],strlen(payloads[i]));f.length=ax25_finish(f.bytes,p+strlen(payloads[i]));
            APRS_PacketInfo info;assert(APRS_DecodePacket(&f,&info)&&info.type==types[i]);
            uint32_t w=writes,e=erases;
            accept(&f,-90,4000);
            if(mode&(1u<<i))added++;else assert(w==writes&&e==erases);
            assert(APRS_PacketLogCount()==added&&!notice_until);
        }
    }
    // Migration from v0.3.0 inherits the parent switches once, not on each boot.
    for(unsigned mode=0;mode<4;mode++){
        memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();assert(APRS_StoreInit());
        gAprsSettings.filter_schema=0;
        uint16_t old=APRS_FILTER_V2|APRS_PREVIEW_BIT|APRS_PREVIEW_LIGHT|
            (mode&1?APRS_FILTER_BIT(APRS_PACKET_POSITION):0)|
            (mode&2?APRS_FILTER_BIT(APRS_PACKET_OTHER):0);
        gAprsSettings.filter=old;assert(APRS_StoreProfile());
        uint32_t w=writes,e=erases;
        APRS_StoreTestReboot();assert(APRS_StoreInit());
        assert(writes==w&&erases==e);
        assert(gAprsSettings.filter_schema==APRS_FILTER_SCHEMA);
        assert(gAprsSettings.filter==(old|(mode&1?APRS_FILTER_BIT(APRS_PACKET_MICE):0)|(mode&2?APRS_FILTER_BIT(APRS_PACKET_NMEA):0)));
        gAprsSettings.filter^=APRS_FILTER_BIT(APRS_PACKET_MICE)|APRS_FILTER_BIT(APRS_PACKET_NMEA);
        uint16_t updated=gAprsSettings.filter;assert(APRS_StoreProfile());APRS_StoreTestReboot();assert(APRS_StoreInit());
        assert(gAprsSettings.filter==updated);
    }
    puts("PASS: independent Position/Mic-E/NMEA/Other filters, all 16 combinations, zero rejected writes, legacy settings migration");
}

static void test_chirp_profile(void){
    memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();assert(APRS_StoreInit());
    APRS_Message m={.unread=true};strcpy(m.peer,"TA1ABC-7");strcpy(m.text,"persistent");
    assert(APRS_StoreAdd(APRS_INBOX,&m));
    APRS_Frame f;assert(APRS_BuildSms(&f,"TA1ABC-7",APRS_PATH_DIRECT,"TA4CCG-3","log","1"));
    assert(APRS_PacketLogAppend(&f,1,144800,-90));
    uint8_t data[128];uint32_t w=writes,e=erases;
    assert(APRS_StoreChirpRead(data)&&writes==w&&erases==e);
    assert(data[122]==0xa8&&data[123]==0x86);
    data[0]=1;memcpy(data+4,"TA4CCG",7);data[11]=3;
    data[12]=0;data[13]=0x30; // V2 + NMEA only
    data[14]=2;data[15]='/';data[16]='[';data[17]=1;
    const uint8_t digits[]={3,7,4,6,5,0,0,3,0,3,1,0,0};
    memcpy(data+18,digits,sizeof digits);memcpy(data+32,"CHIRP",6);
    data[122]=0xa3;data[123]=0xda;
    assert(APRS_StoreChirpWrite(data));
    uint8_t readback[128];assert(APRS_StoreChirpRead(readback)&&!memcmp(data,readback,128));
    APRS_StoreTestReboot();assert(APRS_StoreChirpRead(readback)&&!memcmp(data,readback,128));
    assert(APRS_StoreGet(APRS_INBOX,0,&m)&&m.unread&&!strcmp(m.text,"persistent")&&APRS_PacketLogCount()==1);
    w=writes;e=erases;data[0]=3;assert(!APRS_StoreChirpWrite(data)&&w==writes&&e==erases);data[0]=1;
    data[122]=0;assert(!APRS_StoreChirpWrite(data)&&w==writes&&e==erases);data[122]=0xa3;
    data[17]=1;data[18]=9;data[19]=9;assert(!APRS_StoreChirpWrite(data)&&w==writes&&e==erases);
    data[18]=3;data[19]=7;data[11]=9;fail_at=writes+2;
    assert(!APRS_StoreChirpWrite(data));fail_at=0;
    assert(APRS_StoreChirpRead(data)&&data[11]==3);
    APRS_StoreTestReboot();assert(APRS_StoreChirpRead(data)&&data[11]==3&&APRS_StoreCount(APRS_INBOX)==1);
    puts("PASS: CHIRP profile wire, exact readback, persisted settings and CALLTX, invalid input, interrupted write, retained Inbox and Log");
}

static void test_age(void)
{
    memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();APRS_StoreInit();
    host_tick=1000;
    APRS_Message inbox={.unread=true},sent={.status=APRS_PENDING};
    strcpy(inbox.peer,"TA1ABC-7");strcpy(inbox.text,"in");
    strcpy(sent.peer,"TA1ABC-7");strcpy(sent.text,"out");strcpy(sent.id,"42");
    assert(APRS_StoreAdd(APRS_INBOX,&inbox)&&APRS_StoreAdd(APRS_SENT,&sent));
    APRS_Frame f;assert(APRS_BuildSms(&f,"TA1ABC-7",APRS_PATH_DIRECT,"TA4CCG-6","age","42"));
    assert(APRS_PacketLogAppend(&f,APRS_LOG_STAMP,144800,-90));
    APRS_LogRecord r;assert(APRS_PacketLogRead(0,&r)&&APRS_PacketLogTime(&r)==1);
    host_tick=1439*6000;
    inbox.unread=false;assert(APRS_StorePut(APRS_INBOX,0,&inbox));
    APRS_Sms receipt={.type=APRS_SMS_ACK};strcpy(receipt.from,"TA1ABC-7");strcpy(receipt.id,"42");
    assert(APRS_StoreReceipt(&receipt));
    assert(APRS_StoreAdd(APRS_INBOX,&inbox)&&APRS_StoreTime(APRS_INBOX,0)==((4001u<<16)|1440u));
    assert(APRS_PacketLogAppend(&f,APRS_LOG_STAMP,144800,-90));
    assert(APRS_StoreProfile());APRS_StoreTestReboot();host_tick=0;assert(APRS_StoreInit());
    assert(APRS_StoreTime(APRS_INBOX,0)==((4001u<<16)|1440u)&&APRS_StoreTime(APRS_INBOX,1)==1);
    assert(APRS_StoreTime(APRS_SENT,0)==1);
    assert(APRS_PacketLogRead(0,&r)&&APRS_PacketLogTime(&r)==((4001u<<16)|1440u));
    assert(APRS_PacketLogRead(1,&r)&&APRS_PacketLogTime(&r)==1);
    r.uptime_seconds=33000;assert(!APRS_PacketLogTime(&r));
    puts("PASS: midnight and 23:59 timestamps survive read, ACK, compaction and reboot, legacy uptime hidden");
}

/* Independent legacy bytes, matching the disassembled v0.2.3 offsets. */
static void legacy_fixture(void){
    memset(flash,0xff,sizeof flash);APRS_StoreTestReboot();
    uint8_t h[144]={0},r[104]={0};
    uint32_t val=0x41505232u;memcpy(h,&val,4);val=1;memcpy(h+4,&val,4);memcpy(h+8,&val,4);
    h[12]=h[13]=h[14]=h[15]=1;memcpy(h+16,"TA4CCG",6);h[23]=3;
    uint16_t filter=APRS_FILTER_V2|APRS_FILTER_BIT(APRS_PACKET_PRIVATE_MESSAGE);memcpy(h+24,&filter,2);
    h[27]='/';h[28]='[';val=144800;memcpy(h+136,&val,4);h[141]=1;
    uint16_t crc=CRC_CalculateSeed(h+4,138,0xffff);memcpy(h+142,&crc,2);memcpy(flash,h,144);
    val=0x41505332u;memcpy(r,&val,4);r[8]=r[9]=1;memcpy(r+11,"TA4CCG-6",8);memcpy(r+21,"17",2);memcpy(r+27,"legacy",6);val=1;memcpy(r+96,&val,4);
    crc=CRC_CalculateSeed(r+4,96,0xffff);memcpy(r+100,&crc,2);memcpy(flash+256,r,104);
    assert(APRS_StoreInit()&&gAprsSettings.ssid==3&&gAprsSettings.frequency_khz==144800);
    APRS_Message m;assert(APRS_StoreCount(APRS_INBOX)==1&&APRS_StoreGet(APRS_INBOX,0,&m)&&!strcmp(m.peer,"TA4CCG-6")&&!strcmp(m.text,"legacy"));
    assert(!APRS_StoreTime(APRS_INBOX,0));
    assert(APRS_StoreProfile());APRS_StoreTestReboot();assert(APRS_StoreGet(APRS_INBOX,0,&m)&&!strcmp(m.text,"legacy"));
    puts("PASS: independent v0.2.3 on-flash layout fixture and compaction");
}
int main(void){
    legacy_fixture();APRS_StoreTestReboot();
    memset(flash,0xff,sizeof flash);
    assert(APRS_StoreInit());assert(!gAprsSettings.enabled);
    gAprsSettings.enabled=true;strcpy(gAprsSettings.callsign,"TA4CCG");gAprsSettings.ssid=3;
    assert(APRS_StoreProfile());
    APRS_Message m={.used=true,.unread=true};strcpy(m.peer,"TA4CCG-6");strcpy(m.id,"0");strcpy(m.text,"First");
    assert(APRS_StoreAdd(APRS_INBOX,&m));
    APRS_Sms sms={.type=APRS_SMS_TEXT};strcpy(sms.from,m.peer);strcpy(sms.id,m.id);strcpy(sms.text,m.text);
    assert(APRS_StoreDuplicate(&sms));strcpy(sms.text,"Different text");assert(!APRS_StoreDuplicate(&sms));
    for(unsigned i=0;i<120;i++){snprintf(m.text,sizeof m.text,"%u",i);assert(APRS_StoreAdd(APRS_INBOX,&m));}
    APRS_StoreTestReboot();assert(APRS_StoreCount(APRS_INBOX)==32);
    assert(APRS_StoreGet(APRS_INBOX,0,&m)&&!strcmp(m.text,"119"));
    gAprsSettings.ssid=7;fail_at=writes+2;assert(!APRS_StoreProfile());fail_at=0;APRS_StoreTestReboot();assert(APRS_StoreInit()&&gAprsSettings.ssid==3);
    APRS_Message sent={.status=APRS_PENDING};strcpy(sent.peer,"TA1ABC-7");strcpy(sent.id,"567");strcpy(sent.text,"test");
    assert(APRS_StoreAdd(APRS_SENT,&sent));
    APRS_Sms receipt={.type=APRS_SMS_ACK};strcpy(receipt.from,"TA1ABC-8");strcpy(receipt.id,"567");
    assert(!APRS_StoreReceipt(&receipt));strcpy(receipt.from,"TA1ABC-7");strcpy(receipt.id,"56");
    assert(!APRS_StoreReceipt(&receipt));strcpy(receipt.id,"567");assert(APRS_StoreReceipt(&receipt));
    uint32_t before=writes;assert(!APRS_StoreReceipt(&receipt)&&writes==before);
    receipt.type=APRS_SMS_REJ;assert(!APRS_StoreReceipt(&receipt)&&writes==before);
    APRS_StoreTestReboot();assert(APRS_StoreGet(APRS_SENT,0,&m)&&m.status==APRS_ACKED);
    APRS_Frame f;assert(APRS_BuildSms(&f,"TA1ABC",APRS_PATH_DIRECT,"TA4CCG-6","hello","123"));
    for(unsigned i=0;i<150;i++)assert(APRS_PacketLogAppend(&f,i,144800,-80));
    assert(APRS_PacketLogCount()==64);APRS_StoreTestReboot();assert(APRS_PacketLogCount()==64);APRS_LogRecord r;assert(APRS_PacketLogRead(0,&r)&&r.uptime_seconds==149);assert(APRS_PacketLogRead(63,&r)&&r.uptime_seconds==86);assert(!APRS_PacketLogRead(64,&r));
    test_receive();test_position_filters();test_chirp_profile();test_age();
    memset(flash,0xff,sizeof flash);flash[0]=0;APRS_StoreTestReboot();before=writes;uint32_t e=erases;assert(!APRS_StoreInit());assert(!APRS_StoreProfile()&&writes==before&&erases==e);
    puts("PASS: persistent profile, SMS, vault rotation, interrupted commit, 64-packet log, address bounds, foreign vault protection");
}
