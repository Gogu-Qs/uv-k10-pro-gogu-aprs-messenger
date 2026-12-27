/* UI integration with a simulated real APRS NOR store. */
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include "../../App/app/aprs/aprs_ui.c"
#include "../../App/apps/aprsmsg/aprsmsg_frame.h"
#include "gogufw_storage.h"
#undef snprintf
#undef sprintf
#undef vsnprintf
#undef printf
EEPROM_Config_t gEeprom;
uint8_t gUpdateStatus;
bool gUpdateDisplay;
int32_t gSubMenuSelection;
GUI_DisplayType_t gScreenToDisplay,gRequestDisplayScreen;
uint8_t gFrameBuffer[FRAME_LINES][LCD_WIDTH];
static char badge_seen[18],title_seen[20],tiny_first[34],footer_right[12],footer_center[20],footer_left[20];
static unsigned normal_chars,tiny_chars,icon_pixels,first_y,selected_y,lock_toggles;
static char mark_seen;
static unsigned age_rows,age_old,age_now,age_min;
static uint32_t host_tick;
void FormatDay(char *s,uint16_t day){(void)day;strcpy(s,"25/12/2026");}
uint32_t LocalStamp(void){return (4001u<<16)+(host_tick/6000+1);}
uint32_t SCHEDULER_GetTick10ms(void){return host_tick;}
static uint8_t flash[GOGU_APRS_LOG_END-GOGU_APRS_VAULT_BASE];
static uint32_t writes,fail_at,reads;
static uint32_t offset(uint32_t a,uint32_t n){assert(a>=GOGU_APRS_VAULT_BASE&&a<=GOGU_APRS_LOG_END&&n<=GOGU_APRS_LOG_END-a);return a-GOGU_APRS_VAULT_BASE;}
void PY25Q16_ReadBufferSafe(uint32_t a,void*b,uint32_t n){reads++;memcpy(b,flash+offset(a,n),n);}
void PY25Q16_WriteBuffer(uint32_t a,const void*b,uint32_t n,bool append){(void)append;uint8_t*p=flash+offset(a,n);if(++writes==fail_at)return;for(uint32_t i=0;i<n;i++){uint8_t x=((const uint8_t*)b)[i];assert((p[i]&x)==x);p[i]&=x;}}
void PY25Q16_SectorErase(uint32_t a){assert(a%4096==0);memset(flash+offset(a,4096),0xff,4096);}
extern void APRS_StoreTestReboot(void);
const freq_band_table_t frequencyBandTable[]={{1800000,13000000},{13000000,17400000}};
FREQUENCY_Band_t FREQUENCY_GetBand(uint32_t f){return f>=13000000?1:0;}
int snprintf_(char*b,size_t n,const char*f,...){va_list ap;va_start(ap,f);int r=vsnprintf(b,n,f,ap);va_end(ap);return r;}
bool APRS_ServiceEnabled(void){APRS_StoreInit();return gAprsSettings.enabled;}
bool APRS_ServiceSend(const char*t,const char*s){
    APRS_Message m={.status=APRS_PENDING,.id="987"};
    strcpy(m.peer,t);strcpy(m.text,s);return APRS_StoreAdd(APRS_SENT,&m);
}
void APRS_ServiceRefreshUnread(void){}
static geonav_handoff_t nav_target;
static unsigned nav_count;
static char first_mark;
bool APP_LaunchGeoNav(const void *target){memcpy(&nav_target,target,sizeof nav_target);nav_count++;return true;}
void APRS_ServiceDrawSendNotice(bool main_screen){(void)main_screen;}
void UI_DisplayUnlockKeyboard(uint8_t line){(void)line;}
void COMMON_KeypadLockToggle(void){lock_toggles++;gEeprom.KEY_LOCK=!gEeprom.KEY_LOCK;}
void UI_DisplayClear(void){memset(gFrameBuffer,0,sizeof gFrameBuffer);normal_chars=tiny_chars=icon_pixels=0;first_y=255;selected_y=255;tiny_first[0]=0;mark_seen=0;age_rows=age_old=age_now=age_min=0;}
void UI_GOGU_DrawHeader(const char*h,const char*b){if(h)strcpy(title_seen,h);strcpy(badge_seen,b?b:"");}
void UI_GOGU_DrawDottedSeparator(uint8_t y){assert(y<56);}
void UI_GOGU_DrawFooter(const char*a,const char*b,const char*c){strcpy(footer_left,a?a:"");strcpy(footer_center,b?b:"");strcpy(footer_right,c?c:"");}
void GUI_DisplaySmallest(const char*s,uint8_t x,uint8_t y,bool status,bool fill){(void)status;(void)fill;assert(x+strlen(s)*4<=128&&y+5<=56);tiny_chars+=strlen(s);if(x==64&&y==11&&strlen(s)==16)assert(!strncmp(s,"25/12/2026 ",11));if(x==56&&y==11)mark_seen=s[0];if(y>=10&&y<first_y){first_y=y;strcpy(tiny_first,s);}}
void UI_GOGU_PrintSmallAtY(const char*s,uint8_t x,uint8_t y,bool inv){(void)inv;assert(x+strlen(s)*7<=128&&y+7<=46&&y>=11);normal_chars+=strlen(s);if(y<first_y){first_mark=s[0];first_y=y;}
    if(!strcmp(s,"00:00")||!strcmp(s,"--:--")||!strcmp(s,"00:01")){
        assert(x+strlen(s)*7==128);age_rows++;age_old+=!strcmp(s,"--:--");age_now+=!strcmp(s,"00:00");age_min+=!strcmp(s,"00:01");
    }}
void UI_PrintStringSmallNormal(const char*s,uint8_t x,uint8_t end,uint8_t line){assert((end?(size_t)end+1:x+strlen(s)*7)<=128&&line<7);normal_chars+=strlen(s);}
void UI_PrintStringSmallBold(const char*s,uint8_t x,uint8_t end,uint8_t line){UI_PrintStringSmallNormal(s,x,end,line);}
void UI_PrintString(const char*s,uint8_t x,uint8_t end,uint8_t line,uint8_t w){(void)w;UI_PrintStringSmallNormal(s,x,end,line);}
void UI_GOGU_InvertArea(uint8_t x,uint8_t e,uint8_t y,uint8_t h){assert(x<=e&&e<128&&y>=10&&y+h<=46);selected_y=y;}
void UI_GOGU_InvertBand(uint8_t y,uint8_t h){UI_GOGU_InvertArea(0,127,y,h);}
void UI_DrawPixelBuffer(uint8_t(*b)[128],uint8_t x,uint8_t y,bool on){assert(x<128&&y<56);if(on)b[y/8][x]|=1u<<(y%8);icon_pixels++;}
void UI_DrawLineBuffer(uint8_t(*b)[128],int16_t x,int16_t y,int16_t e,int16_t f,bool on){assert(x>=0&&e<128&&y>=10&&f<46);(void)b;(void)on;}
void ST7565_BlitFullScreen(void){}
void GENERIC_Key_PTT(bool p){(void)p;}
static void press(KEY_Code_t k){APRS_UI_Keys(k,true,false);}
int main(void)
{
    memset(flash,0xff,sizeof flash);
    APRS_StoreInit();gAprsSettings.enabled=true;strcpy(gAprsSettings.callsign,"TA4ABC");gAprsSettings.ssid=7;
    assert(APRS_StoreProfile());APRS_Frame frame;assert(!APRS_BuildBeacon(&frame,&gAprsSettings));
    char value[32];
    gSubMenuSelection=APRS_UI_MenuLoad(POSITION);
    for(const char*d="3746500303100";*d;d++)APRS_UI_MenuKey(POSITION,*d-'0',true,false);
    assert(APRS_UI_MenuSave(POSITION,0));APRS_StoreTestReboot();APRS_StoreInit();
    assert(APRS_PositionValid(&gAprsSettings)&&APRS_BuildBeacon(&frame,&gAprsSettings));
    APRS_PacketInfo info;assert(APRS_DecodePacket(&frame,&info));assert(!memcmp(frame.bytes+info.info_offset,"=3746.50N/03031.00E",19));
    assert(!gAprsGps && gAprsPower==6);
    assert(APRS_UI_MenuSave(POS_SOURCE,1));
    for(int power=0;power<=6;power++){
        assert(APRS_UI_MenuSave(AP_POWER,power));
        APRS_StoreTestReboot();APRS_StoreInit();
        assert(APRS_UI_MenuLoad(AP_POWER)==power && APRS_UI_MenuLoad(POS_SOURCE)==1);
    }
    assert(!APRS_UI_MenuSave(AP_POWER,7));
    fail_at=writes+2;
    assert(!APRS_UI_MenuSave(POS_SOURCE,0)&&gAprsGps);
    fail_at=0;
    assert(APRS_UI_MenuSave(POS_SOURCE,0));
    APRS_StoreTestReboot();APRS_StoreInit();
    assert(!gAprsGps&&!memcmp(gAprsSettings.position,(const uint8_t[]){3,7,4,6,5,0,0,3,0,3,1,0,0},13));
    puts("PASS: FIXED/GPS, seven APRS power settings, retained fixed coordinates, interrupted save");
    // Error is visible, previous persisted position remains usable.
    gSubMenuSelection=APRS_UI_MenuLoad(POSITION);APRS_UI_MenuKey(POSITION,KEY_9,true,false);
    assert(!APRS_UI_MenuSave(POSITION,0)&&!strcmp(notice,"INVALID"));
    assert(APRS_BuildBeacon(&frame,&gAprsSettings));
    gSubMenuSelection=APRS_UI_MenuLoad(POSITION);fail_at=writes+2;
    assert(!APRS_UI_MenuSave(POSITION,0)&&!strcmp(notice,"STORE ERR"));fail_at=0;
    APRS_StoreTestReboot();APRS_StoreInit();assert(APRS_BuildBeacon(&frame,&gAprsSettings));
    for(int i=0;i<188;i++){gSubMenuSelection=i;UI_DisplayClear();assert(APRS_UI_MenuDraw(SYMBOL,value,true)&&icon_pixels>0);}
    for(int i=0;i<24;i++){host_tick=i*100;assert(APRS_PacketLogAppend(&frame,APRS_LOG_STAMP,144800,-90));}
    APRS_UI_Open();APRS_UI_Display();assert(!strcmp(title_seen,"APRS")&&!badge_seen[0]&&first_y==11&&selected_y==10);
    for(int i=0;i<3;i++)press(KEY_DOWN);
    APRS_UI_Display();assert(selected_y==37);uint8_t log_icon[sizeof(gFrameBuffer)];memcpy(log_icon,gFrameBuffer,sizeof(log_icon));home=0;APRS_UI_Display();assert(memcmp(log_icon,gFrameBuffer,sizeof(log_icon)));home=3;press(KEY_MENU);APRS_UI_Display();assert(!strcmp(title_seen,"APRS LOG")&&!strcmp(badge_seen,"1/24")&&first_y==11&&age_rows==4&&age_now==4);
    press(KEY_MENU);APRS_UI_Display();assert(normal_chars==5&&icon_pixels>0&&first_y==11);assert(!strcmp(footer_center,"1: GeoNav")&&!strcmp(title_seen,"TA4ABC-7")&&!strcmp(tiny_first,"POS"));
    geonav_handoff_t me={0};
    assert(mice_coordinates((const uint8_t*)"x,5l \x1c[/","TXUPX9",&me));
    assert(me.lat_cas==17585340&&me.lon_cas==817500);
    assert(!mice_coordinates((const uint8_t*)"x,5l \x1c[/","TXUPXZ",&me));
    uint32_t seq=selected_sequence;press(KEY_1);assert(nav_count==1&&nav_target.flags==GEONAV_HAS_POS);
    assert(nav_target.lat_cas==13599000&&nav_target.lon_cas==10986000&&!strcmp(nav_target.label,"TA4ABC-7"));
    assert(screen==PACKET&&selected_sequence==seq&&gRequestDisplayScreen==DISPLAY_APRS);
    press(KEY_DOWN);APRS_UI_Display();assert(!strcmp(badge_seen,"2/24"));press(KEY_UP);APRS_UI_Display();assert(!strcmp(badge_seen,"1/24"));
    APRS_UI_DrawPreview();assert(screen==PACKET&&icon_pixels>0&&normal_chars>0&&first_y==11);
    press(KEY_EXIT);press(KEY_EXIT);press(KEY_DOWN);APRS_UI_Display();assert(home==0&&!strcmp(title_seen,"APRS"));
    APRS_Message m={0};strcpy(m.peer,"TA4ABC-15");memset(m.text,'Z',67);m.text[67]=0;m.unread=true;
    for(int i=0;i<2;i++){assert(APRS_StoreAdd(APRS_INBOX,&m));m.status=i?APRS_ACKED:APRS_FAILED;assert(APRS_StoreAdd(APRS_SENT,&m));}
    APRS_UI_Open();press(KEY_MENU);APRS_UI_Display();assert(age_now==2);
    gScreenToDisplay=DISPLAY_APRS;APRS_UI_Tick();gUpdateDisplay=false;host_tick+=6000;APRS_UI_Tick500ms();assert(gUpdateDisplay);
    APRS_UI_Display();assert(age_now==2);
    press(KEY_MENU);APRS_UI_Display();
    assert(normal_chars==67&&first_y==11&&!strcmp(tiny_first,"FROM: TA4ABC-15")&&!strcmp(badge_seen,"1/2")&&!strcmp(footer_center,"F:DEL"));
    press(KEY_DOWN);APRS_UI_Display();assert(!strcmp(badge_seen,"2/2"));assert(!APRS_StoreUnread());
    press(KEY_UP);APRS_UI_Display();assert(!strcmp(badge_seen,"1/2"));
    APRS_UI_Open();press(KEY_DOWN);press(KEY_DOWN);press(KEY_MENU);APRS_UI_Display();assert(age_now==2);
    press(KEY_MENU);APRS_UI_Display();
    assert(normal_chars==67&&!strcmp(tiny_first,"TO: TA4ABC-15")&&!strcmp(badge_seen,"1/2")&&mark_seen=='+');
    press(KEY_DOWN);APRS_UI_Display();assert(!strcmp(badge_seen,"2/2")&&mark_seen=='x');
    APRS_UI_Keys(KEY_F,true,false);assert(APRS_StoreCount(APRS_SENT)==2);
    APRS_UI_Keys(KEY_F,true,true);APRS_UI_Keys(KEY_F,false,true);assert(lock_toggles==1&&APRS_StoreCount(APRS_SENT)==2);gEeprom.KEY_LOCK=false;
    compose(m.peer,m.text);APRS_UI_Display();assert(first_y==24);press(KEY_MENU);APRS_UI_Display();assert(first_y==11&&!strcmp(tiny_first,"TO: TA4ABC-15")&&!strcmp(badge_seen,"67/67")&&!strcmp(footer_right,"EXIT"));
    // Compose/EXIT leaves the two live mailboxes untouched.
    press(KEY_EXIT);APRS_UI_Display();assert(screen==HOME&&!strcmp(title_seen,"APRS"));
    assert(APRS_StoreCount(APRS_INBOX)==2 && APRS_StoreCount(APRS_SENT)==2);
    compose("TA4CCG","");
    press(KEY_1); APRS_UI_Keys(KEY_1,false,false);
    press(KEY_5); APRS_UI_Keys(KEY_5,true,true); APRS_UI_Keys(KEY_5,false,true);
    assert(!strcmp(to,"TA4CCG-5")); press(KEY_MENU); assert(screen==TEXT);
    press(KEY_1); APRS_UI_Keys(KEY_1,false,false); assert(!strcmp(body,"."));
    compose("TA4CCG-99","");press(KEY_MENU);assert(screen==TO&&!strcmp(notice,"INVALID"));
    for(int i=0;i<2;i++){APRS_UI_Keys(KEY_F,true,false);APRS_UI_Keys(KEY_F,false,false);}
    APRS_UI_Keys(KEY_7,true,false);APRS_UI_Keys(KEY_7,true,true);APRS_UI_Keys(KEY_7,false,true);
    press(KEY_MENU);assert(screen==TEXT&&!strcmp(to,"TA4CCG-7"));
    APRS_UI_Keys(KEY_2,true,false);APRS_UI_Keys(KEY_2,false,false);assert(!strcmp(body,"A"));
    press(KEY_EXIT);assert(screen==HOME);
    // Preview renders the same full log layout, including a long SMS beyond the former one-line limit.
    assert(APRS_BuildSms(&frame,"TA1ABC-7",APRS_PATH_DIRECT,"TA4ABC-7",m.text,"42"));
    assert(APRS_PacketLogAppend(&frame,25,144800,-80));
    m.unread=true;assert(APRS_StoreAdd(APRS_INBOX,&m));
    unsigned saved_writes=writes;
    APRS_UI_DrawPreview();assert(screen==HOME&&normal_chars==0&&tiny_chars>=67+11&&first_y==11);
    assert(APRS_StoreUnread()&&writes==saved_writes); // preview never reads/deletes SMS
    APRS_UI_OpenLog();press(KEY_MENU);APRS_UI_Display();assert(strcmp(footer_center,"1: GeoNav")!=0);
    press(KEY_1);APRS_UI_Display();assert(!strcmp(footer_center,"NO POSITION"));
    press(KEY_EXIT);press(KEY_EXIT);
    // Third-party frames show the inner station, not the outer iGate.
    uint8_t *end=ax25_ui_header(frame.bytes,"TA0GAT",1);
    const char *third="}TA3DEF-4>APRS,TCPIP*:!3746.50N/03031.00E[Third party";
    memcpy(end,third,strlen(third));frame.length=ax25_finish(frame.bytes,end+strlen(third));
    assert(APRS_PacketLogAppend(&frame,26,144800,-75));
    APRS_UI_OpenLog();press(KEY_MENU);APRS_UI_Display();assert(!strcmp(title_seen,"TA3DEF-4")&&!strcmp(footer_center,"1: GeoNav")&&!strcmp(tiny_first,"POS"));
    press(KEY_1);assert(!strcmp(nav_target.label,"TA3DEF-4"));
    press(KEY_EXIT);press(KEY_EXIT);
    // Reboot retains all records but retains the original timestamps.
    APRS_StoreTestReboot();APRS_StoreInit();host_tick=0;
    APRS_UI_Open();press(KEY_MENU);APRS_UI_Display();assert(age_now==2&&age_min==1);
    APRS_UI_Open();press(KEY_DOWN);press(KEY_DOWN);press(KEY_MENU);APRS_UI_Display();assert(age_now==2);
    APRS_UI_OpenLog();APRS_UI_Display();assert(age_old==2&&age_now==2);
    // Preview is a persistent, independent option; the filter editor cannot lose it.
    assert(APRS_UI_MenuLoad(PREVIEW)==0);assert(APRS_UI_MenuSave(PREVIEW,1));
    APRS_UI_MenuLoad(FILT);gSubMenuSelection=APRS_PACKET_POSITION;APRS_UI_MenuKey(FILT,KEY_F,true,false);assert(APRS_UI_MenuSave(FILT,0));
    APRS_StoreTestReboot();APRS_StoreInit();assert(APRS_UI_MenuLoad(PREVIEW)==1&&!APRS_FilterAllows(&gAprsSettings,APRS_PACKET_POSITION));
    assert(APRS_UI_MenuSave(PREVIEW,2));APRS_StoreTestReboot();APRS_StoreInit();
    assert(APRS_UI_MenuLoad(PREVIEW)==2&&!APRS_FilterAllows(&gAprsSettings,APRS_PACKET_POSITION));
    gSubMenuSelection=2;assert(!APRS_UI_MenuDraw(PREVIEW,value,false)&&!strcmp(value,"ON\nBACKLIGHT"));
    assert(APRS_UI_MenuSave(PREVIEW,0));assert(!APRS_FilterAllows(&gAprsSettings,APRS_PACKET_POSITION));
    APRS_UI_OpenSetting(COMMENT);memset(body,'Z',89);body[89]=0;edit_start(body,89,0);APRS_UI_Display();assert(first_y==11&&!strcmp(badge_seen,"89/89"));
    // Fill the real journals. New arrivals must never leave an expired reader active.
    for(unsigned i=0;i<100;i++)assert(APRS_PacketLogAppend(&frame,i,144800,-75));
    APRS_StoreTestReboot();APRS_UI_OpenLog();assert(count()==64);
    for(int i=1;i<64;i++){
        APRS_UI_Keys(KEY_DOWN,true,true);assert(cursor_index==i);
    }
    reads=0;APRS_UI_Display();assert(reads==8); // four rows, header and payload each
    press(KEY_MENU);assert(screen==PACKET);
    reads=0;APRS_UI_Display();assert(reads==2);
    for(int i=62;i>=0;i--){
        APRS_UI_Keys(KEY_UP,true,true);assert(cursor_index==i && screen==PACKET);
    }
    uint32_t chosen=selected_sequence;
    assert(APRS_PacketLogAppend(&frame,150,144800,-75));
    APRS_UI_Display();assert(cursor_index==1 && selected_sequence==chosen);
    press(KEY_UP);press(KEY_UP);assert(cursor_index==63);
    assert(APRS_PacketLogAppend(&frame,151,144800,-75));
    reads=0;APRS_UI_Display();
    assert(!reads && screen==LOG && !cursor_index && !strcmp(footer_center,"EXPIRED"));
    APRS_UI_Display();assert(!strcmp(badge_seen,"1/64"));
    press(KEY_DOWN);assert(cursor_index==1);press(KEY_EXIT);assert(screen==HOME);
    APRS_UI_OpenLog();press(KEY_UP);press(KEY_MENU);
    assert(APRS_PacketLogAppend(&frame,152,144800,-75));
    APRS_UI_Keys(KEY_DOWN,true,true);assert(screen==LOG && !cursor_index);
    for(int box=APRS_INBOX;box<=APRS_SENT;box++){
        unsigned limit=box==APRS_INBOX?APRS_INBOX_MAX:APRS_SENT_MAX;
        m.unread=false;
        for(unsigned i=0;i<limit;i++)assert(APRS_StoreAdd(box,&m));
        APRS_UI_Open();home=box==APRS_INBOX?0:2;press(KEY_MENU);
        assert(screen==LIST && count()==limit);
        for(unsigned i=1;i<limit;i++){
            APRS_UI_Keys(KEY_DOWN,true,true);assert(cursor_index==i);
        }
        press(KEY_MENU);assert(screen==DETAIL);
        for(int i=limit-2;i>=0;i--){
            APRS_UI_Keys(KEY_UP,true,true);assert(cursor_index==i && screen==DETAIL);
        }
        chosen=selected_order;
        assert(APRS_StoreAdd(box,&m));APRS_UI_Display();
        assert(cursor_index==1 && selected_order==chosen);
        press(KEY_UP);press(KEY_UP);assert(cursor_index==limit-1);
        assert(APRS_StoreAdd(box,&m));reads=0;APRS_UI_Display();
        assert(!reads && screen==LIST && !cursor_index && !strcmp(footer_center,"EXPIRED"));
        APRS_UI_Display();press(KEY_DOWN);assert(cursor_index==1);
        press(KEY_EXIT);assert(screen==HOME);
    }
    compose("TA4CCG-5","hello");press(KEY_MENU);press(KEY_MENU);
    assert(screen==LIST && kind==APRS_SENT && !cursor_index && home==2);
    APRS_UI_Display();assert(first_mark=='?');
    APRS_Sms ack={.type=APRS_SMS_ACK,.from="TA4CCG-5",.id="987"};
    assert(APRS_StoreReceipt(&ack));APRS_UI_Display();assert(first_mark=='+');
    puts("PASS: held list/read navigation, bounded reads, 64/32/16 rollover, EXIT and sent redirect");
    puts("PASS: APPOS persisted + rebooted beacon; storage/validation feedback; 188 visible symbols; pixel bounds; log/SMS browsing, unread, font and counters");
}
void FW_ASSETS_Read(const void *src,void *dst,uint32_t n){memcpy(dst,src,n);}
void FW_ASSETS_ReadStr(char *dst,const char *src,uint32_t n){memcpy(dst,src,n);dst[n-1]=0;}
int32_t RX_freq_check(uint32_t f){return f<1800000u||f>99999900u;}
