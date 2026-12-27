/* Screen integration test with mock storage/RF and real AX.25 core/symbols.
 * Does not simulate flash writes, radio timing or actual multiboot firmware. */
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include "aprs_ui.c"
#include "apps/aprsmsg/aprsmsg_frame.h"
#undef snprintf
#undef sprintf
#undef vsnprintf
#undef printf
#include <stdlib.h>
#include "font.h"
EEPROM_Config_t gEeprom;
APRS_Settings gAprsSettings;
uint8_t gAprsPower,gAprsBeacon; bool gAprsGps;
uint8_t gUpdateStatus;
bool gUpdateDisplay;
int32_t gSubMenuSelection;
GUI_DisplayType_t gScreenToDisplay,gRequestDisplayScreen;
uint8_t gFrameBuffer[FRAME_LINES][LCD_WIDTH];
static APRS_LogRecord records[64];
static uint8_t nr;static uint32_t seq;
static unsigned writes,nav_count,send_count,locks,body_normal,body_bold;
static bool check_packet,check_preview,painting_text;
typedef struct{int x0,y0,x1,y1;} InkBounds;
static InkBounds text_rects[24],ink;
static unsigned rect_count;
static void text_begin(void){painting_text=true;ink=(InkBounds){128,56,-1,-1};}
static void text_end(void){
    painting_text=false;
    if(!check_packet||ink.x1<0||ink.y0<11||ink.y0>=49)return;
    assert(ink.y1<=(check_preview?54:44));
    for(unsigned i=0;i<rect_count;i++){
        InkBounds r=text_rects[i];
        if(r.x1<ink.x0||ink.x1<r.x0)continue;
        /* An entire clear pixel row between vertically adjacent text. */
        if(!(r.y1+2<=ink.y0||ink.y1+2<=r.y0)){
            fprintf(stderr,"Text collision: (%d,%d)-(%d,%d) vs (%d,%d)-(%d,%d)\n",r.x0,r.y0,r.x1,r.y1,ink.x0,ink.y0,ink.x1,ink.y1);
            abort();
        }
    }
    assert(rect_count<sizeof text_rects/sizeof text_rects[0]);text_rects[rect_count++]=ink;
}
static bool send_ok=true;
static char last_to[10],last_text[68],head[20],badge_seen[18],footer_l[32],footer_c[32],footer_r[32];
static char drawn[4096];static size_t used;
static geonav_handoff_t nav_target;
static void track(const char *s){size_t n=strlen(s);assert(used+n+2<sizeof drawn);memcpy(drawn+used,s,n);used+=n;drawn[used++]='\n';drawn[used]=0;}
const freq_band_table_t frequencyBandTable[]={{1800000,13000000},{13000000,17400000}};
FREQUENCY_Band_t FREQUENCY_GetBand(uint32_t f){return f>=13000000?1:0;}
int snprintf_(char*b,size_t n,const char*f,...){va_list ap;va_start(ap,f);int r=vsnprintf(b,n,f,ap);va_end(ap);return r;}
bool APRS_ServiceEnabled(void){return gAprsSettings.enabled;}
bool APRS_ServiceSend(const char*t,const char*s){strcpy(last_to,t);strcpy(last_text,s);send_count++;return send_ok;}
void APRS_ServiceRefreshUnread(void){writes++;}
void APRS_ServiceDrawSendNotice(bool main_screen){(void)main_screen;}
bool APRS_StorePut(uint8_t k,uint8_t i,const APRS_Message*m){(void)k;(void)i;(void)m;writes++;return true;}
bool APRS_StoreSelected(uint8_t k,uint32_t order,uint8_t *index,APRS_Message *m){(void)k;(void)order;(void)index;(void)m;return false;}
bool APRS_StoreGet(uint8_t k,uint8_t i,APRS_Message*m){(void)k;(void)i;(void)m;return false;}
uint8_t APRS_StoreCount(uint8_t k){(void)k;return 0;}
uint16_t APRS_StoreTime(uint8_t k,uint8_t i){(void)k;(void)i;return 0;}
bool APRS_StoreProfile(void){writes++;return true;}
bool APRS_PacketLogRead(uint8_t i,APRS_LogRecord*r){if(i>=nr)return false;*r=records[i];return true;}
uint32_t APRS_PacketLogHead(void){return seq;}
uint8_t APRS_PacketLogCount(void){return nr;}
uint16_t APRS_PacketLogTime(const APRS_LogRecord*r){return r->uptime_seconds;}
static void log_frame(const char* call,const char* info)
{
    assert(nr<64);memmove(records+1,records,nr++*sizeof(records[0]));
    APRS_LogRecord *r=records;memset(r,0,sizeof(*r));r->sequence=++seq;r->frequency_khz=144800;r->rssi_dbm=-89;r->uptime_seconds=120;
    uint8_t *p=ax25_ui_header(r->frame.bytes,call,7);size_t n=strlen(info);
    assert(p-r->frame.bytes+n+2<=sizeof r->frame.bytes);memcpy(p,info,n);
    r->frame.length=ax25_finish(r->frame.bytes,p+n);
    APRS_PacketInfo parsed;assert(APRS_DecodePacket(&r->frame,&parsed));
}
bool APP_LaunchGeoNav(const void *target){memcpy(&nav_target,target,sizeof nav_target);nav_count++;return true;}
void UI_DisplayUnlockKeyboard(uint8_t line){(void)line;}
void COMMON_KeypadLockToggle(void){locks++;gEeprom.KEY_LOCK=!gEeprom.KEY_LOCK;}
void UI_DisplayClear(void){memset(gFrameBuffer,0,sizeof gFrameBuffer);used=0;body_normal=body_bold=rect_count=0;drawn[0]=0;head[0]=badge_seen[0]=footer_l[0]=footer_c[0]=footer_r[0]=0;}
void UI_DrawPixelBuffer(uint8_t(*b)[128],uint8_t x,uint8_t y,bool on){
    assert(x<128&&y<56);
    if(on){
        if(check_packet&&b[y/8][x]&(1u<<(y%8))){
            fprintf(stderr,"Repeated pixel in packet screen at %u,%u\n",x,y);abort();
        }
        b[y/8][x]|=1u<<(y%8);
        if(check_packet&&painting_text){
            if(x<ink.x0)ink.x0=x;
            if(x>ink.x1)ink.x1=x;
            if(y<ink.y0)ink.y0=y;
            if(y>ink.y1)ink.y1=y;
        }
    }else b[y/8][x]&=~(1u<<(y%8));
}
void UI_DrawLineBuffer(uint8_t(*b)[128],int16_t x,int16_t y,int16_t e,int16_t f,bool on){
    int dx=abs(e-x),dy=-abs(f-y),sx=x<e?1:-1,sy=y<f?1:-1,err=dx+dy;
    for(;;){assert(x>=0&&x<128&&y>=0&&y<56);UI_DrawPixelBuffer(b,x,y,on);if(x==e&&y==f)return;int d=2*err;if(d>=dy){err+=dy;x+=sx;}if(d<=dx){err+=dx;y+=sy;}}
}
void UI_GOGU_DrawDottedSeparator(uint8_t y){for(uint8_t x=1;x<127;x+=4)UI_DrawLineBuffer(gFrameBuffer,x,y,x+1,y,true);}
void GUI_DisplaySmallest(const char*s,uint8_t x,uint8_t y,bool status,bool fill){
    (void)status;(void)fill;assert(x+strlen(s)*4<=128&&y+6<=56);track(s);text_begin();
    for(unsigned i=0;s[i];i++)if(s[i]>=' '&&s[i]<127)
        for(unsigned c=0;c<3;c++)for(unsigned j=0;j<6;j++)
            if(gFont3x5[(unsigned)s[i]-32][c]&(1u<<j))UI_DrawPixelBuffer(gFrameBuffer,x+i*4+c,y+j,true);
    text_end();
}
static void normal(const char*s,uint8_t x,uint8_t y,bool bold){
    assert(x+strlen(s)*7<=128&&y+8<=56);track(s);text_begin();if(bold&&y>=11)body_bold++;
    const uint8_t *font=FONT_GetSmallFont(0,bold);
    for(unsigned i=0;s[i];i++)if(s[i]>' '&&s[i]<127){
        uint8_t glyph[6];
#ifdef ENABLE_FEAT_F4HWN_SET_FNT
        FONT_ReadSmallGlyph(font,(uint8_t)s[i]-33,glyph);
#else
        memcpy(glyph, font+((uint8_t)s[i]-33u)*FONT_SMALL_WIDTH, sizeof(glyph));
#endif
        for(unsigned c=0;c<6;c++)for(unsigned j=0;j<8;j++)if(glyph[c]&(1u<<j))UI_DrawPixelBuffer(gFrameBuffer,x+i*7+c,y+j,true);
    }
    text_end();
}
void UI_GOGU_PrintSmallAtY(const char*s,uint8_t x,uint8_t y,bool inv){(void)inv;assert(y>=11&&y+7<=46);body_normal++;normal(s,x,y,false);}
void UI_PrintStringSmallNormal(const char*s,uint8_t x,uint8_t end,uint8_t line){if(end>x)x+=(end-x+1-strlen(s)*7)/2;normal(s,x+1,line*8,false);}
void UI_PrintStringSmallBold(const char*s,uint8_t x,uint8_t end,uint8_t line){if(end>x)x+=(end-x+1-strlen(s)*7)/2;normal(s,x+1,line*8,true);}
void UI_PrintString(const char*s,uint8_t x,uint8_t end,uint8_t line,uint8_t w){(void)w;UI_PrintStringSmallNormal(s,x,end,line);}
void UI_GOGU_DrawHeader(const char*h,const char*b){if(h){strcpy(head,h);UI_PrintStringSmallBold(h,0,127,0);}strcpy(badge_seen,b?b:"");if(b)GUI_DisplaySmallest(b,127-strlen(b)*4,2,false,true);}
void UI_GOGU_DrawFooter(const char*a,const char*b,const char*c){strcpy(footer_l,a?a:"");strcpy(footer_c,b?b:"");strcpy(footer_r,c?c:"");UI_GOGU_DrawDottedSeparator(46);if(a)GUI_DisplaySmallest(a,1,49,false,true);if(b)GUI_DisplaySmallest(b,(128-strlen(b)*4)/2,49,false,true);if(c)GUI_DisplaySmallest(c,128-strlen(c)*4,49,false,true);}
void UI_GOGU_InvertArea(uint8_t x,uint8_t e,uint8_t y,uint8_t h){assert(x<=e&&e<128&&y>=10&&y+h<=46);for(unsigned j=y;j<y+h;j++)for(unsigned i=x;i<=e;i++)gFrameBuffer[j/8][i]^=1u<<(j%8);}
void UI_GOGU_InvertBand(uint8_t y,uint8_t h){UI_GOGU_InvertArea(0,127,y,h);}
void ST7565_BlitFullScreen(void){}
void GENERIC_Key_PTT(bool p){(void)p;}
void FW_ASSETS_Read(const void *src,void *dst,uint32_t n){memcpy(dst,src,n);}
void FW_ASSETS_ReadStr(char *dst,const char *src,uint32_t n){memcpy(dst,src,n);dst[n-1]=0;}
static void press(KEY_Code_t k){APRS_UI_Keys(k,true,false);}
static void draw(void){check_packet=screen==PACKET;check_preview=false;APRS_UI_Display();check_packet=false;}
static void preview_draw(void){check_packet=check_preview=true;APRS_UI_DrawPreview();check_packet=check_preview=false;}
static void snapshot(const char *path){FILE*f=fopen(path,"wb");assert(f);fprintf(f,"P5\n128 56\n255\n");for(int y=0;y<56;y++)for(int x=0;x<128;x++)fputc(gFrameBuffer[y/8][x]&(1u<<(y%8))?0:255,f);fclose(f);}
static void position(void){
    log_frame("TA2KRE","!3959.80N/03330.30E[Person");
    APRS_UI_OpenLog();press(KEY_MENU);draw();
    assert(!strcmp(head,"TA2KRE-7")&&!strcmp(footer_l,"REPLY")&&!strcmp(footer_c,"1: GeoNav"));
    assert(strstr(drawn,"LAT N39 59.80'")&&strstr(drawn,"LON E033 30.30'")&&strstr(drawn,"Person"));
    geonav_handoff_t target={0};assert(packet_target(records,&(APRS_PacketInfo){0},&target)==false);
    assert(APRS_DecodePacket(&records[0].frame,&(APRS_PacketInfo){0}));
    assert(body_bold==2);snapshot("position.pgm");
    uint32_t selected=selected_sequence;uint8_t saved_page=page;
    preview_draw();assert(screen==PACKET&&selected_sequence==selected&&page==saved_page&&writes==0&&!footer_l[0]);assert(body_bold==2);snapshot("preview.pgm");
    press(KEY_STAR);draw();assert(raw_view&&strstr(drawn,"!3959.80N/03330.30E[Person"));snapshot("raw.pgm");
    press(KEY_MENU);assert(screen==TEXT&&reply_from_log&&!strcmp(to,"TA2KRE-7")&&!body[0]);
    log_frame("TA3NEW",">new packet");press(KEY_EXIT);draw();assert(screen==PACKET&&selected_sequence==selected&&!strcmp(badge_seen,"2/2")&&raw_view);
    press(KEY_STAR);draw();assert(!raw_view);
    press(KEY_1);assert(nav_count==1&&!strcmp(nav_target.label,"TA2KRE-7")&&nav_target.lat_cas==14398800);
    press(KEY_MENU);APRS_UI_Keys(KEY_2,true,false);APRS_UI_Keys(KEY_2,false,false);send_ok=false;press(KEY_MENU);assert(screen==TEXT&&!strcmp(body,"A"));send_ok=true;press(KEY_MENU);
    assert(screen==LIST&&kind==APRS_SENT&&!cursor_index&&!strcmp(last_to,"TA2KRE-7")&&!strcmp(last_text,"A")&&send_count==2);
    APRS_UI_OpenLog();press(KEY_DOWN);press(KEY_MENU);
    press(KEY_UP);draw();assert(!strcmp(head,"TA3NEW-7")&&!strcmp(badge_seen,"1/2"));
    press(KEY_DOWN);draw();assert(!strcmp(head,"TA2KRE-7"));
    APRS_UI_Keys(KEY_F,true,true);assert(locks==1&&screen==PACKET);
    APRS_UI_Keys(KEY_F,false,true);gEeprom.KEY_LOCK=false;
}
int main(void){
    APRS_SettingsDefaults(&gAprsSettings);gAprsSettings.enabled=true;strcpy(gAprsSettings.callsign,"TA4CCG");gAprsSettings.ssid=3;
    const char *d="3959800323500";for(unsigned i=0;i<13;i++)gAprsSettings.position[i]=d[i]-'0';gAprsSettings.position_valid=true;
    position();
    /* Every standard symbol must decode within its asset and LCD bounds. */
    for(unsigned i=0;i<188;i++){
        UI_DisplayClear();assert(symbol_preview(i<94?'/':'\\','!'+i%94,80,20));
        bool pixels=false;for(unsigned y=0;y<FRAME_LINES;y++)for(unsigned x=0;x<LCD_WIDTH;x++)pixels|=gFrameBuffer[y][x]!=0;
        assert(pixels);
        char name[15];symbol_name(i,name);assert(name[0]&&strlen(name)<=14);
        UI_DisplayClear();gSubMenuSelection=i;char label[34];assert(APRS_UI_MenuDraw(SYMBOL,label,true));assert(strstr(drawn,name));
    }
    UI_DisplayClear();gSubMenuSelection='['-'!';char symbol_label[34];assert(APRS_UI_MenuDraw(SYMBOL,symbol_label,true));assert(strstr(drawn,"PERSON"));
    char compressed[32]="!/!!!!!!!![!!!Compressed";
    uint32_t a=(uint32_t)((90.0-37.775)*380926),b=(uint32_t)((180.0+30.5166667)*190463);
    for(int i=5;i>=2;i--){compressed[i]=33+a%91;a/=91;compressed[i+4]=33+b%91;b/=91;}
    log_frame("TA4CMP",compressed);
    APRS_UI_OpenLog();press(KEY_MENU);draw();assert(strstr(drawn,"LAT N37 46.50'")&&strstr(drawn,"LON E030 31.00'")&&!strcmp(footer_c,"1: GeoNav"));
    log_frame("TA4WX","_12191200c315s007g011t065h62b10172");
    APRS_UI_OpenLog();press(KEY_MENU);draw();
    assert(strstr(drawn,"18.3 C")&&strstr(drawn,"62%")&&strstr(drawn,"11km/h")&&body_normal==0&&body_bold==2&&packet_pages==1);
    assert(strstr(drawn,"WIND 315")&&strstr(drawn,"1017.2hPa"));snapshot("weather.pgm");
    preview_draw();assert(body_normal==0&&body_bold==4);snapshot("weather-preview.pgm");
    log_frame("TA4LONG","!3746.50N/03031.00E[ABCDEFGHIJKLMNOPQRSTUVWabcdefghijklmnopqrstuvw1234567890-tail-of-preview");
    APRS_UI_OpenLog();press(KEY_MENU);draw();
    assert(strstr(drawn,"ABCDEFGHIJKLMNOPQRSTU")&&strstr(drawn,"VWabcdefghijklmnopqrs")&&!strstr(drawn,"tail-of-preview")&&body_normal==0&&body_bold==2);snapshot("position-long.pgm");
    preview_draw();
    assert(strstr(drawn,"ABCDEFGHIJKLMNOPQRSTU")&&strstr(drawn,"VWabcdefghijklmnopqrs")&&strstr(drawn,"1234567890-tail-of-preview")&&body_normal==0&&body_bold==2);
    snapshot("preview-long.pgm");
    char desc[110]="!3746.50N/03031.00E[";
    for(unsigned i=20;i<109;i++)desc[i]="gypqj"[i%5];
    desc[109]=0;
    log_frame("TA4DESC",desc);APRS_UI_OpenLog();press(KEY_MENU);draw();
    for(unsigned x=0;x<84;x++)for(unsigned y=31;y<=45;y+=7)assert(!(gFrameBuffer[y/8][x]&(1u<<(y%8))));
    snapshot("position-descenders.pgm");preview_draw();snapshot("preview-descenders.pgm");
    gAprsSettings.position_valid=false;draw();assert(strstr(drawn,"QTH NOT SET"));preview_draw();gAprsSettings.position_valid=true;
    /* Static dial and filled needle have no shared pixel for all headings. */
    unsigned char compass[16][sizeof gFrameBuffer];
    for(unsigned i=0;i<16;i++){
        UI_DisplayClear();check_packet=true;view_compass(i);check_packet=false;
        memcpy(compass[i],gFrameBuffer,sizeof gFrameBuffer);
        for(unsigned j=0;j<i;j++)assert(memcmp(compass[i],compass[j],sizeof gFrameBuffer));
    }
    log_frame("TA4WX","_12191200c359s999g999t999h00b65535");APRS_UI_OpenLog();press(KEY_MENU);draw();preview_draw();
    log_frame("TA4CCG",":TA4CCG-3 :Hello! APRS test message. 73 from Isparta.{42");
    APRS_UI_OpenLog();press(KEY_MENU);draw();
    assert(strstr(drawn,"TO: TA4CCG-3")&&strstr(drawn,"Hello! APRS test message.")&&!strstr(drawn,"{42"));snapshot("message.pgm");
    preview_draw();assert(!strstr(drawn,"{42")&&writes==0);
    press(KEY_STAR);draw();assert(strstr(drawn,"{42"));
    log_frame("TA0GAT","}TA3DEF-4>APRS,TCPIP*:!3746.50N/03031.00E[Third party");
    APRS_UI_OpenLog();press(KEY_MENU);draw();assert(!strcmp(head,"TA3DEF-4"));
    press(KEY_MENU);assert(!strcmp(to,"TA3DEF-4"));press(KEY_EXIT);
    log_frame("TA4WX","!3746.50N/03031.00E_315/012g023t-05h00b09999");
    APRS_UI_OpenLog();press(KEY_MENU);draw();assert(strstr(drawn,"-20.6 C")&&strstr(drawn,"100%")&&packet_pages==2);
    APRS_UI_Keys(KEY_F,false,false);draw();assert(strstr(drawn,"LAT N37 46.50'")&&page==1);snapshot("weather-detail.pgm");
    log_frame("TA4OBJ",";OBJECT   *191200z3746.50N/03031.00E[Object");
    APRS_UI_OpenLog();press(KEY_MENU);draw();assert(strstr(drawn,"LAT N37 46.50'")&&!strcmp(footer_c,"1: GeoNav"));
    /* Malformed/truncated info fields and extreme lengths must not read past the frame or draw outside LCD. */
    const char* bad[]={"!",";","_","_12191200t..","!9059.99N/18099.99E[","!0000.00N/00000.00E[",":ABC      :",")a!","!3746.50N/03031.00E_"};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++){log_frame("TA1BAD",bad[i]);APRS_UI_OpenLog();press(KEY_MENU);draw();preview_draw();press(KEY_STAR);draw();}
    char long_raw[300];memset(long_raw,'Z',sizeof long_raw-1);long_raw[0]='>';long_raw[298]='Q';long_raw[299]=0;
    log_frame("TA1LNG",long_raw);APRS_UI_OpenLog();press(KEY_MENU);draw();assert(packet_pages==3&&page==0&&strstr(drawn,"F:1/3"));
    APRS_UI_Keys(KEY_F,false,false);APRS_UI_Keys(KEY_F,false,false);draw();assert(page==2&&strstr(drawn,"Q"));
    press(KEY_STAR);draw();assert(raw_view&&packet_pages==2&&page==0);
    APRS_UI_Keys(KEY_F,false,false);draw();assert(page==1&&strstr(drawn,"Q"));
    const uint8_t prev_page=page;preview_draw();assert(page==prev_page&&raw_view&&screen==PACKET&&writes==0);
    press(KEY_MENU);assert(screen==TEXT&&!strcmp(to,"TA1LNG-7"));press(KEY_EXIT);draw();assert(screen==PACKET&&raw_view&&page==1);
    puts("PASS: 188 symbols, bold Preview/Log values, structured F pages, star RAW pages, GeoNav/reply/lock, malformed and maximum packets, LCD bounds");
}
