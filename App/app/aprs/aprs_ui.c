/* SPDX-License-Identifier: Apache-2.0 */
#include "app/aprs/aprs_ui.h"
#include "app/aprs/aprs_service.h"
#include "app/text_input.h"
#include "app/generic.h"
#include "app/common.h"
#include "apps/app_overlay.h"
#include "apps/geonav_handoff.h"
#include "ui/helper.h"
#include "ui/ui.h"
#include "ui/menu.h"
#include "settings.h"
#include "driver/st7565.h"
#include "misc.h"
#include "fw_assets.h"
#include "frequencies.h"
#include "external/printf/printf.h"
#include <string.h>
#include "aprs_symbols.h"

#ifdef __clang__
#define APRS_SIZE_OPT
#else
#define APRS_SIZE_OPT __attribute__((optimize("Oz")))
#endif

enum {HOME,LIST,DETAIL,TO,TEXT,LOG,PACKET,SETTING};
enum {ON,FREQ,BCN,SSID,ACK,BEEP,LED,FILT,PATH,SYMBOL,COMMENT,POSITION,POS_SOURCE,AP_POWER,PREVIEW};
static const char items[][9] FW_ASSET={"INBOX","COMPOSE","SENT","APRS LOG"};
static const char types[][11] FW_ASSET={"OTHER","MESSAGE","POSITION","STATUS","WEATHER","TELEMETRY","OBJECT","ITEM","QUERY","CAPABILITY","PRIVATE","MIC-E","NMEA"};
static const char paths[][16] FW_ASSET={"DIRECT","WIDE1-1","WIDE1-1\nWIDE2-1","ARISS"};
static const char delivery[]="?+xx ";
static uint8_t screen,home,kind,cursor_index,hemisphere,page;
static uint16_t mask;
static uint8_t coord[13],digit_cursor,packet_pages;
static uint32_t selected_order, selected_sequence, selected_head;
static char to[10],body[90];
static TEXT_INPUT_Editor_t editor;
static const char *notice;
static bool menu_origin, held_digit, raw_view, reply_from_log;
static uint8_t reply_page;
static void refresh(void){gUpdateDisplay=true;}
/* Reconstructed from the callers and previous host tests. */
static void open(uint8_t s){screen=s;page=0;notice=NULL;gRequestDisplayScreen=DISPLAY_APRS;refresh();}
void APRS_UI_Open(void){APRS_ServiceEnabled();reply_from_log=false;raw_view=false;menu_origin=false;home=0;cursor_index=0;open(HOME);}
void APRS_UI_OpenLog(void){APRS_ServiceEnabled();reply_from_log=false;raw_view=false;menu_origin=false;home=3;cursor_index=0;open(LOG);}
static void leave(void){gRequestDisplayScreen=menu_origin?DISPLAY_MENU:DISPLAY_MAIN;refresh();}
static void title(const char *s,const char *badge){UI_DisplayClear();UI_GOGU_DrawHeader(s,badge);UI_GOGU_DrawDottedSeparator(9);}
static void tiny(const char *s,uint8_t x,uint8_t y){char b[33];uint8_t n=0,max=(128u-x)/4u;while(*s&&n<max){unsigned char c=*s++;b[n++]=c>=32&&c<127?c:'?';}b[n]=0;GUI_DisplaySmallest(b,x,y,false,true);}
#include "app/local_clock.h"
static void detail_time(uint32_t stamp)
{
    char b[17];
    if (stamp>>16) {
        FormatDay(b,stamp>>16);
        b[10]=' ';
        FormatMinute(b+11,(uint16_t)stamp);
        tiny(b,64,11);
    } else {
        FormatMinute(b,(uint16_t)stamp);
        tiny(b,108,11);
    }
}
static void row(const char *s,uint16_t stamp,uint8_t y,bool selected)
{
    UI_GOGU_PrintSmallAtY(s,1,y,false);char b[6]; FormatMinute(b,stamp);UI_GOGU_PrintSmallAtY(b,93,y,false);
    if(selected)UI_GOGU_InvertBand(y-1,9);
}
static void wrap(const char *s,uint16_t len,bool normal,bool icon)
{
    for(uint8_t i=0;i<4&&len;i++){
        char b[33];uint8_t n=normal?18:icon&&i==0?28:32;
        if(len<n)n=len;
        memcpy(b,s,n);b[n]=0;
        if(normal)UI_GOGU_PrintSmallAtY(b,0,18+i*7,false);
        else tiny(b,0,23+i*6);
        s+=n;len-=n;
    }
}
/* Compact, indexed labels live in external assets with the bitmap table. */
#include "aprs_symbol_names.h"
static void symbol_name(uint8_t index,char *b)
{
    if(index>=188){*b=0;return;}
    uint16_t off;
    FW_ASSETS_Read(&symbol_name_offsets[index],&off,sizeof(off));
    FW_ASSETS_ReadStr(b,symbol_name_text+off,15);
}
static bool symbol_preview(uint8_t table,uint8_t code,uint8_t sx,uint8_t sy)
{
    if(code<'!'||code>'~')return false;
    uint8_t index=code-'!'+(table=='/'?0:94);
    if(table=='E'&&code=='0')index=188;
    if(table=='Y'&&code=='Y')index=189;
    uint16_t offset;
    FW_ASSETS_Read(&symbol_offsets[index],&offset,sizeof(offset));
    uint8_t bytes[30]={0};
    if(offset>=sizeof symbol_data)return false;
    unsigned len=sizeof symbol_data-offset;FW_ASSETS_Read(symbol_data+offset,bytes,len<sizeof bytes?len:sizeof bytes);
    const uint8_t *p=bytes;
    uint16_t r=0;
    for(uint8_t y=0;y<15;){
        if(p>=bytes+sizeof(bytes))return false;
        uint8_t a=*p++,n=1;
        if(a&128){if(p>=bytes+sizeof bytes)return false;r=(a&127)|((uint16_t)*p++<<7);}
        else if(a>=112)n=a-111;
        else {if(a>=sizeof symbol_rows/sizeof symbol_rows[0])return false;FW_ASSETS_Read(&symbol_rows[a],&r,sizeof(r));}
        while(n--&&y<15){
            for(uint8_t x=0;x<15;x++)if(r&(1u<<x))UI_DrawPixelBuffer(gFrameBuffer,sx+x,sy+y,true);
            y++;
        }
    }
    return true;
}
/* Extract the position data shared by the symbol and GeoNav views. */
static const uint8_t *packet_position(const APRS_LogRecord *r,const APRS_PacketInfo *info,bool *mic)
{
    const uint8_t *p=r->frame.bytes+info->info_offset;
    uint16_t n=info->info_length;
    if(info->third_party){while(n&&*p!=':'){p++;n--;}if(n){p++;n--;}}
    if(!n)return NULL;
    uint8_t t=*p++;n--;
    *mic=t=='\''||t==0x60||t==0x1c||t==0x1d;
    if(*mic)return n>=8?p:NULL;
    if(t=='/'||t=='@'){if(n<7)return NULL;p+=7;n-=7;}
    else if(t==';'){if(n<17||(p[9]!='*'&&p[9]!='_'))return NULL;p+=17;n-=17;}
    else if(t==')'){
        uint8_t k=0;while(k<n&&k<9&&p[k]!='!'&&p[k]!='_')k++;
        if(!k||k>=n||k>9||(p[k]!='!'&&p[k]!='_'))return NULL;
        p+=k+1;n-=k+1;
    }else if(t!='!'&&t!='=')return NULL;
    if(n>=19&&p[0]>='0'&&p[0]<='9'&&p[4]=='.'&&p[14]=='.')return p;
    if(n>=13&&(p[0]=='/'||p[0]=='\\'||(p[0]>='A'&&p[0]<='Z')||(p[0]>='a'&&p[0]<='j'))){
        for(uint8_t i=1;i<=8;i++)if(p[i]<33||p[i]>123)return NULL;
        return p;
    }
    return NULL;
}
static bool compressed_position(const uint8_t *p){return p[0]<'0'||p[0]>'9';}
static bool position_coordinates(const uint8_t *p,int32_t *lat,int32_t *lon)
{
    if(compressed_position(p)){
        uint32_t a=0,b=0;for(uint8_t i=1;i<=4;i++){a=a*91+p[i]-33;b=b*91+p[i+4]-33;}
        uint32_t y=(uint32_t)(((uint64_t)a*4059025182u+0x80000000u)>>32);
        uint32_t x=(uint32_t)(((uint64_t)b*4059025182u+0x40000000u)>>31);
        if(y>64800000u||x>129600000u)return false;
        *lat=32400000-(int32_t)y;*lon=(int32_t)x-64800000;return true;
    }
    for(uint8_t h=0;h<2;h++){
        const uint8_t *r=p+9u*h;uint32_t deg=0,n=0;
        for(uint8_t k=0;k<7u+h;k++){
            if(k==2u+h){deg=n;n=0;}
            if(k==4u+h)continue;
            uint8_t x=r[k]-'0';if(x>9)return false;
            n=n*10u+x;
        }
        uint32_t v=(deg*6000u+n)*60u;
        uint8_t l=r[7u+h];bool neg=l=='S'+4u*h;
        if(n>=6000u||v>(32400000u<<h)||(!neg&&l!='N'-9u*h))return false;
        *(h?lon:lat)=neg?-(int32_t)v:(int32_t)v;
    }
    return true;
}
/* Mic-E encodes the latitude in the six AX.25 destination characters.
 * Do not invent coordinates from ambiguous digits or an outer iGate tocall. */
static bool mice_coordinates(const uint8_t *p,const char *call,geonav_handoff_t *t)
{
    uint32_t lat=0,deg=0;
    for(uint8_t i=0;i<6;i++){
        uint8_t d=call[i];
        if(d>='P'&&d<='Y')d-='P';
        else if(d>='A'&&d<='J'&&i<3)d-='A';
        else d-='0';
        if(d>9)return false;
        if(i==2){deg=lat;lat=0;}
        lat=lat*10+d;
    }
    uint32_t ldeg=(uint8_t)(p[0]-28u)+(call[4]>='P'?100u:0u);
    if(ldeg>=180u&&ldeg<=189u)ldeg-=80;
    else if(ldeg>=190u&&ldeg<=199u)ldeg-=190;
    uint32_t min=(uint8_t)(p[1]-28u);if(min>=60u)min-=60u;
    uint32_t frac=(uint8_t)(p[2]-28u);
    if(lat>=6000u||deg>90u||min>=60u||frac>99u||ldeg>180u)return false;
    lat=(deg*6000u+lat)*60u;
    uint32_t lon=(ldeg*6000u+min*100u+frac)*60u;
    if(lat>32400000u||lon>64800000u||!(lat|lon))return false;
    t->lat_cas=call[3]>='P'?(int32_t)lat:-(int32_t)lat;
    t->lon_cas=call[5]>='P'?-(int32_t)lon:(int32_t)lon;
    return true;
}
static void footer(const char *a,const char *b,const char *c){UI_GOGU_DrawFooter(a,notice?notice:b,c);}
static void edit_start(char *buf,uint8_t max,uint8_t mode){TEXT_INPUT_Start(&editor,buf,max);editor.mode=mode;editor.upper=mode==0;}
static uint8_t count(void){return screen==LOG||screen==PACKET?APRS_PacketLogCount():APRS_StoreCount(kind);}
static void nav(KEY_Code_t k,uint8_t n,uint8_t *pos){if(!n){*pos=0;return;}if(k==KEY_UP)*pos=*pos?*pos-1:n-1;else *pos=(*pos+1)%n;}
static void compose(const char *dest,const char *text)
{
    reply_from_log=false;strcpy(to,dest);strcpy(body,text);
    open(TO);edit_start(to,9,0);editor.address=true;
}
void APRS_UI_OpenSetting(uint8_t item)
{
    APRS_ServiceEnabled();menu_origin=true;(void)item;
    strcpy(body,gAprsSettings.comment);
    open(SETTING);edit_start(body,89,0);
}
static void save_setting(void)
{
    APRS_Settings previous=gAprsSettings;
    strcpy(gAprsSettings.comment,body);
    if(APRS_StoreProfile()){gUpdateStatus=true;leave();return;}
    gAprsSettings=previous;notice="STORE ERR";
}
int32_t APRS_UI_MenuLoad(uint8_t item)
{
    APRS_ServiceEnabled();notice=NULL;digit_cursor=0;mask=gAprsSettings.filter;hemisphere=gAprsSettings.hemisphere;
    memcpy(coord,gAprsSettings.position,sizeof(coord));
    switch(item){
    case ON:return gAprsSettings.enabled;
    case PREVIEW:return (gAprsSettings.filter&APRS_PREVIEW_BIT)?(gAprsSettings.filter&APRS_PREVIEW_LIGHT?2:1):0;
    case BCN:return gAprsBeacon;
    case POS_SOURCE:return gAprsGps;
    case AP_POWER:return gAprsPower;
    case FREQ:return gAprsSettings.frequency_khz;
    case SSID:return gAprsSettings.ssid;
    case ACK:return gAprsSettings.ack;
    case BEEP:return gAprsSettings.beep;
    case LED:return gAprsSettings.led;
    case PATH:return gAprsSettings.path;
    case SYMBOL:return (gAprsSettings.symbol_table=='\\'?94:0)+gAprsSettings.symbol_code-'!';
    default:return 0;
    }
}
bool APRS_UI_MenuSave(uint8_t item,int32_t value)
{
    uint8_t old_power=gAprsPower,old_bcn=gAprsBeacon;
    bool old_gps=gAprsGps;
    APRS_Settings previous=gAprsSettings,*s=&gAprsSettings;notice="INVALID";
    switch(item){
    case BCN:if((unsigned)value>5)return false;gAprsBeacon=value;break;
    case POS_SOURCE:gAprsGps=value;break;
    case AP_POWER:if((unsigned)value>6u)return false;gAprsPower=value;break;
    case ON:s->enabled=value;break;
    case PREVIEW:s->filter=(s->filter&~(APRS_PREVIEW_BIT|APRS_PREVIEW_LIGHT))|(value?APRS_PREVIEW_BIT:0)|(value==2?APRS_PREVIEW_LIGHT:0);break;
    case FREQ:{
        uint32_t f=(uint32_t)value*100u;FREQUENCY_Band_t band=FREQUENCY_GetBand(f);
        if(value<18000||value>999999||f<frequencyBandTable[band].lower||f>=frequencyBandTable[band].upper)return false;
        s->frequency_khz=value;break;}
    case SSID:s->ssid=value;break;
    case ACK:s->ack=value;break;
    case BEEP:s->beep=value;break;
    case LED:s->led=value;break;
    case FILT:s->filter=mask;break;
    case PATH:s->path=value;break;
    case SYMBOL:s->symbol_code='!'+value%94;s->symbol_table=value>=94?'\\':'/';break;
    case POSITION:
        memcpy(s->position,coord,sizeof(coord));s->position_valid=true;s->hemisphere=hemisphere;
        if(!APRS_PositionValid(s)){gAprsSettings=previous;return false;}
        break;
    default:return false;
    }
    if(APRS_StoreProfile()){gUpdateStatus=true;notice=NULL;return true;}
    gAprsGps=old_gps;gAprsBeacon=old_bcn;gAprsPower=old_power;gAprsSettings=previous;notice="STORE ERR";return false;
}
static void coordinate_row(uint8_t first,uint8_t n,uint8_t line,char hemi,bool editing)
{
    char b[12];uint8_t p=0,c=255;
    const uint8_t *d=editing?coord:gAprsSettings.position;
    for(uint8_t i=0;i<n;i++){
        if(i==n-4)b[p++]=' ';
        if(i==n-2)b[p++]='.';
        if(editing&&first+i==digit_cursor)c=p;
        b[p++]='0'+d[first+i];
    }
    b[p++]=' ';b[p++]=hemi;b[p]=0;
    uint8_t x=50+(78-p*7)/2;
    UI_PrintStringSmallNormal(b,x,0,line);
    if(c!=255){char one[2]={b[c],0};UI_PrintStringSmallBold(one,x+7*c,0,line);}
}
bool APRS_UI_MenuDraw(uint8_t item,char *b,bool editing)
{
    int32_t v=gSubMenuSelection;
    if(editing&&(item==FREQ||item==POSITION||item==FILT)){
        snprintf(b,16,"%u/%u",item==FILT?(unsigned)v+1:digit_cursor+1u,item==FREQ?6u:item==POSITION?13u:APRS_PACKET_TYPE_COUNT);
        UI_GOGU_DrawHeader(NULL,b);
    }
    switch(item){
    case FREQ:{
        snprintf(b,16,"%03u.%03u",(unsigned)v/1000,(unsigned)v%1000);
        UI_PrintStringSmallNormal(b,65,0,2);
        if(editing){uint8_t c=digit_cursor+(digit_cursor>=3);char one[2]={b[c],0};UI_PrintStringSmallBold(one,65+7*c,0,2);}
        return true;}
    case POSITION:{
        uint8_t h=editing?hemisphere:gAprsSettings.hemisphere;
        coordinate_row(0,6,2,h&1?'S':'N',editing);
        coordinate_row(6,7,4,h&2?'W':'E',editing);
        if(editing)GUI_DisplaySmallest(notice?notice:"*:N/S E/W",55,48,false,true);
        return true;}
    case FILT:{
        if(!editing){strcpy(b,"EDIT");break;}
        uint8_t t=(uint8_t)v;if(t>=APRS_PACKET_TYPE_COUNT)t=0;
        FW_ASSETS_STRCPY(b,types,t);UI_PrintStringSmallBold(b,50,127,1);
        if(t==APRS_PACKET_PRIVATE_MESSAGE)UI_PrintStringSmallBold("MESSAGE",50,127,2);
        UI_PrintString(mask&APRS_FILTER_BIT(t)?"ON":"OFF",50,127,3,8);
        GUI_DisplaySmallest("F:TOGGLE",55,48,false,true);
        return true;}
    case BCN:{static const char intervals[][4] FW_ASSET={"OFF","30s","1m","5m","10m","30m"};
        FW_ASSETS_STRCPY(b,intervals,v);break;}
    case COMMENT:{
        const char *p=gAprsSettings.comment;
        if(!*p){strcpy(b,"EMPTY");break;}
        for(uint8_t y=10;*p&&y<46;y+=7){
            uint8_t n=0;while(*p&&n<19)b[n++]=*p++;
            b[n]=0;tiny(b,50,y);
        }
        return true;}
    case PATH:FW_ASSETS_STRCPY(b,paths,v);break;
    case SYMBOL:
        snprintf(b,4,"%c%c",v>=94?'\\':'/','!'+v%94);
        UI_PrintStringSmallBold(b,50,127,1);
        symbol_preview(b[0],b[1],82,20);
        symbol_name(v,b);if(*b)tiny(b,52,40);
        if(editing){snprintf(b,16,"%u/188",(unsigned)v+1);UI_GOGU_DrawHeader(NULL,b);}
        return true;
    case POS_SOURCE:strcpy(b,v?"GPS":"FIXED");break;
    case SSID:snprintf(b,4,"%u",(unsigned)v);break;
    case LED:strcpy(b,v==2?"GREEN\nLONG":v==1?"GREEN":"OFF");break;
    case PREVIEW:strcpy(b,v==2?"ON\nBACKLIGHT":v==1?"ON NO\nBACKLIGHT":"OFF");break;
    default:strcpy(b,v?"ON":"OFF");break;
    }
    return false;
}
bool APRS_UI_MenuKey(uint8_t item,KEY_Code_t k,bool pressed,bool held)
{
    if(item==FILT&&k==KEY_F){
        if(pressed&&!held)mask^=APRS_FILTER_BIT(gSubMenuSelection);
    }else if(item==SYMBOL&&k==KEY_STAR){
        if(pressed&&!held)gSubMenuSelection=(gSubMenuSelection+94)%188;
    }else if((item==FREQ||item==POSITION)&&(k<=KEY_9||k==KEY_UP||k==KEY_DOWN||k==KEY_STAR)){
        if(!pressed)return true;
        uint8_t n=item==POSITION?13:6;
        if(k<=KEY_9&&!held){
            if(item==POSITION)coord[digit_cursor]=k;
            else{
                uint32_t power=1;for(uint8_t i=digit_cursor+1;i<6;i++)power*=10;
                gSubMenuSelection+=((int32_t)k-gSubMenuSelection/(int32_t)power%10)*(int32_t)power;
            }
            digit_cursor=(digit_cursor+1)%n;
        }else if(k==KEY_STAR&&item==POSITION&&!held)hemisphere^=digit_cursor<6?1:2;
        else if(k==KEY_UP||k==KEY_DOWN){
            bool forward=k==KEY_UP;
            digit_cursor=(digit_cursor+(forward?1:n-1))%n;
        }
    }else return false;
    notice=NULL;refresh();return true;
}
static void read_sms(APRS_Message *m)
{
    selected_order=m->order;
    if(m->unread){m->unread=false;if(APRS_StorePut(kind,cursor_index,m))APRS_ServiceRefreshUnread();}
    open(DETAIL);
}
static bool selected_sms(APRS_Message *m)
{
    return APRS_StoreSelected(kind,selected_order,&cursor_index,m);
}
static void expired(uint8_t list)
{
    cursor_index=0;
    open(list);
    notice="EXPIRED";
    title("APRS",NULL);footer(NULL,NULL,"EXIT");
}
static void select_packet(APRS_LogRecord *r)
{
    if(!APRS_PacketLogRead(cursor_index,r)){expired(LOG);return;}
    selected_sequence=r->sequence;
    selected_head=APRS_PacketLogHead();
    packet_pages=1;
    open(PACKET);
}
static bool selected_packet(APRS_LogRecord *r)
{
    /* The log only prepends. Even across sequence wrap, advance by exactly
       the number of successful appends since this record was selected. */
    uint32_t index=APRS_PacketLogHead()-selected_head+cursor_index;
    if(index>=count()||!APRS_PacketLogRead(index,r)||r->sequence!=selected_sequence)return false;
    cursor_index=index;
    selected_head=APRS_PacketLogHead();
    return true;
}
static void draw_edit(const char *heading,const char *text,bool single)
{
    char b[18];uint8_t c=TEXT_INPUT_GetDisplayCursor(&editor);
    snprintf(b,sizeof(b),"%u/%u",editor.len,editor.max_len);title(heading,b);
    GUI_DisplaySmallest(editor.mode==0?"*:ABC":editor.mode==1?"*:abc":"*:123",0,2,false,true);
    if(single){
        uint8_t x=4+(120-editor.len*7)/2,y=screen==TO?24:11;UI_GOGU_PrintSmallAtY(text,x,y,false);
        x+=c*7;UI_DrawLineBuffer(gFrameBuffer,x,y+7,x+5,y+7,true);return;
    }
    uint8_t y0=11,pitch=10;
    if(screen==TEXT){snprintf(b,sizeof(b),"TO: %s",to);tiny(b,0,11);y0=19;pitch=9;}
    uint8_t first=c/17>2?(c/17-2)*17:0;
    for(uint8_t r=0;r<3;r++){
        uint8_t off=first+r*17;if(off>=editor.len)break;
        uint8_t n=editor.len-off;if(n>17)n=17;
        memcpy(b,text+off,n);b[n]=0;UI_GOGU_PrintSmallAtY(b,1,y0+r*pitch,false);
    }
    uint8_t x=1+(c%17)*7,y=y0+7+((c-first)/17)*pitch;
    UI_DrawLineBuffer(gFrameBuffer,x,y,x+5,y,true);
}
typedef struct {uint16_t offset;uint8_t x,n;} HomeIcon;
static const HomeIcon home_meta[4] FW_ASSET={{0,2,30},{30,4,29},{59,6,23},{82,0,34}};
static const uint32_t home_icons[] FW_ASSET={
    0x003ffff0u,0x00300050u,0x00280090u,0x00280090u,0x00240110u,0x00220110u,0x00210210u,0x00210410u,
    0x00208410u,0x00204810u,0x00205010u,0x00203010u,0x00202010u,0x00202010u,0x00204010u,0x00204010u,
    0x00202010u,0x00202010u,0x00203010u,0x00205010u,0x00204810u,0x00208410u,0x00210410u,0x00210210u,
    0x00220110u,0x00240110u,0x00280090u,0x00280090u,0x00300050u,0x003ffff0u,0x04000000u,0x02000000u,
    0x01800000u,0x01e00000u,0x00e00000u,0x00f00000u,0x00380000u,0x001c0000u,0x000e0000u,0x08070000u,
    0x08038000u,0x0801c000u,0x0800e000u,0x08007000u,0x08003800u,0x08001c00u,0x08000e00u,0x08000700u,
    0x08000380u,0x080001c0u,0x080000e0u,0x08000078u,0x0800003cu,0x0800005au,0x08000022u,0x08000011u,
    0x08000012u,0x0800000au,0x08000004u,0x08000000u,0x08000000u,0x08000000u,0x08000200u,0x08000300u,
    0x08000380u,0x080003c0u,0x080003e0u,0x08fffff0u,0x08fffff8u,0x08fffffcu,0x08fffffeu,0x08fffffcu,
    0x08fffff8u,0x08fffff0u,0x080003e0u,0x080003c0u,0x08000380u,0x08000300u,0x08000200u,0x08000000u,
    0x08000000u,0x08000000u,0x03fffffcu,0x02000004u,0x02000004u,0x02000004u,0x02000fe4u,0x02000824u,
    0x03ff0824u,0x03010824u,0x03010824u,0x03290824u,0x03290824u,0x03290824u,0x03290824u,0x03290824u,
    0x03290824u,0x03290824u,0x03290824u,0x03290be4u,0x03290be4u,0x03290be4u,0x03290be4u,0x03290824u,
    0x03290824u,0x03290fe4u,0x03290004u,0x03010004u,0x03010004u,0x03ff0004u,0x02000004u,0x02000004u,
    0x02000008u,0x02000010u,0x02000020u,0x03ffffc0u,
};

static void draw_home_icon(uint8_t idx)
{
    HomeIcon m;
    FW_ASSETS_Read(&home_meta[idx],&m,sizeof(m));
    uint32_t columns[34];
    FW_ASSETS_Read(home_icons+m.offset,columns,m.n*4u);
    for(uint8_t x=0;x<m.n;x++)
        for(uint8_t y=0;y<28;y++)
            if(columns[x]&(1u<<y))UI_DrawPixelBuffer(gFrameBuffer,86+m.x+x,13+y,true);
}


/* The footer and KEY_1 use exactly the same position validation. */
static bool packet_target(const APRS_LogRecord *r,const APRS_PacketInfo *info,geonav_handoff_t *target)
{
    bool mic;
    const uint8_t *p=packet_position(r,info,&mic);
    return p&&(mic?(!info->third_party&&mice_coordinates(p,info->destination,target)):position_coordinates(p,&target->lat_cas,&target->lon_cas));
}
static void open_geonav(void)
{
    APRS_LogRecord r;APRS_PacketInfo info;
    geonav_handoff_t target={0};
    if(!selected_packet(&r)||!APRS_DecodePacket(&r.frame,&info)||!packet_target(&r,&info,&target)){notice="NO POSITION";return;}
    if(!APRS_DecodeSource(&r.frame,&info,target.label))strcpy(target.label,info.from);
    target.flags=GEONAV_HAS_POS;
    if(!APP_LaunchGeoNav(&target))notice="NO GEONAV";
    gRequestDisplayScreen=DISPLAY_APRS;refresh();
}
#include "aprs_view.inc"

static void log_reply(void)
{
    APRS_LogRecord r;APRS_PacketInfo info;char sender[10],peer[10];
    if(!selected_packet(&r)||!APRS_DecodePacket(&r.frame,&info)||
       !APRS_DecodeSource(&r.frame,&info,sender)||!APRS_NormalizeAddress(sender,peer)){
        notice="INVALID";return;
    }
    strcpy(to,peer);body[0]=0;
    reply_from_log=true;reply_page=page;
    open(TEXT);edit_start(body,67,0);
}
static void finish_compose(void)
{
    if(reply_from_log){reply_from_log=false;open(PACKET);page=reply_page;}
    else open(HOME);
}

/* Draw a bounded span of packet content. Preserve the original payload for
 * explicit RAW mode; structured text and Preview strip the message ID. */
static APRS_SIZE_OPT void view_text(const uint8_t *p,uint16_t len,uint8_t y,uint8_t rows,char *b,uint8_t width)
{
    for(uint8_t line=0;line<rows&&len;line++){
        uint8_t n=len<width?len:width;
        for(uint8_t j=0;j<n;j++)b[j]=p[j]>=32&&p[j]<127?(char)p[j]:'?';
        b[n]=0;tiny(b,0,y+line*7);
        p+=n;len-=n;
    }
}
static APRS_SIZE_OPT void draw_log_packet(bool preview)
{
    APRS_LogRecord r;APRS_PacketInfo info;char b[34],sender[10];
    if(!(preview?APRS_PacketLogRead(0,&r):selected_packet(&r))||!APRS_DecodePacket(&r.frame,&info)){
        if(!preview)expired(LOG);
        return;
    }
    const uint8_t *raw=r.frame.bytes+info.info_offset,*end=raw+info.info_length;
    const uint8_t *payload=APRS_DecodeSource(&r.frame,&info,sender);
    if(!payload){strcpy(sender,info.from);payload=raw;}
    const char *badge=NULL;
    if(!preview){snprintf(b,sizeof(b),"%u/%u",cursor_index+1,count());badge=b;}
    title(sender,badge);

    geonav_handoff_t target={0};
    bool mic=false,geo=packet_target(&r,&info,&target);
    const uint8_t *pos=packet_position(&r,&info,&mic);
    if(!preview&&raw_view){
        uint16_t len=end-raw;uint8_t pages=(len+159u)/160u;
        if(!pages)pages=1;
        if(page>=pages)page=0;
        packet_pages=pages;
        if(pages>1){snprintf(b,sizeof(b),"%u/%u",page+1,pages);tiny(b,0,2);}
        else tiny("*INFO",0,2);
        uint16_t off=(uint16_t)page*160u;
        if(off<len)view_text(raw+off,len-off,11,5,b,32);
        footer("REPLY",pages>1?"F:PAGE":geo?"1: GeoNav":"*:INFO","EXIT");
        return;
    }

    /* 15 tiny glyphs on the left, 16 on the right, one blank column. */
    char type[11];
    FW_ASSETS_STRCPY(type,types,info.type);
    if(info.type==APRS_PACKET_POSITION)strcpy(type,"POS");
    if(info.type==APRS_PACKET_PRIVATE_MESSAGE)strcpy(type,"MESSAGE");
    if(info.type==APRS_PACKET_CAPABILITIES)strcpy(type,"CAP");
    if(info.type==APRS_PACKET_TELEMETRY)strcpy(type,"TEL");
    type[7]=0;
    tiny(type,0,11);
    snprintf(b,sizeof(b),"%ddBm",r.rssi_dbm);tiny(b,32,11);
    detail_time(APRS_PacketLogTime(&r));

    ViewWX wx;
    bool wx_valid=false;
    if(payload<end&&*payload=='_'&&end-payload>=9)
        wx_valid=view_weather_parse(payload+9,end,&wx);
    else if(pos&&!mic&&!compressed_position(pos)&&pos[18]=='_')
        wx_valid=view_weather_parse(pos+19,end,&wx);
    uint8_t pages=1;
    if(wx_valid&&(preview||!page)){
        view_weather(&wx,b,pos?(compressed_position(pos)?pos[0]:pos[8]):'/',preview);
        pages=1+geo;
    }else if(geo){
        view_position(&target,pos,mic,end,b,preview);pages=1+wx_valid;
    }else if(end-payload>=11&&payload[0]==':'&&payload[10]==':'){
        memcpy(b,"TO: ",4);memcpy(b+4,payload+1,9);uint8_t n=13;
        while(n>4&&b[n-1]==' ')n--;
        b[n]=0;tiny(b,0,18);
        const uint8_t *msg=payload+11,*stop=msg;
        while(stop<end&&*stop!='{')stop++;
        view_text(msg,stop-msg,25,preview?4:3,b,32);
    }else{
        /* Unhandled or ambiguous packet types remain readable. */
        uint8_t rows=preview?5:4,width=pos?28:32;uint16_t len=end-payload,per=rows*width,off=preview?0:(uint16_t)page*per;
        if(off<len)view_text(payload+off,len-off,18,rows,b,width);
        if(!preview)pages=(len+per-1u)/per;
        if(pos){bool c=!mic&&compressed_position(pos);symbol_preview(pos[mic?7:c?0:8],pos[mic?6:c?9:18],113,18);}
    }
    if(!preview){
        packet_pages=pages?pages:1;
        if(page>=packet_pages)page=0;
        if(packet_pages>1){snprintf(b,sizeof(b),"F:%u/%u",page+1,packet_pages);tiny(b,0,2);}
        else tiny("*RAW",0,2);
        footer("REPLY",geo?"1: GeoNav":"*:RAW","EXIT");

    }
}

void APRS_UI_DrawPreview(void){draw_log_packet(true);}

void APRS_UI_Display(void)
{
    char b[34];APRS_Message m;uint8_t n;
    switch(screen){
    case HOME:
        title("APRS",NULL);
        for(uint8_t i=0;i<4;i++){uint8_t y=UI_GOGU_CONTENT_ROW_Y(i);FW_ASSETS_STRCPY(b,items,i);UI_GOGU_PrintSmallAtY(b,1,y,false);if(i==home)UI_GOGU_InvertArea(0,63,y-1,9);}
        draw_home_icon(home);
        footer("SELECT",NULL,"EXIT");break;
    case LIST:case LOG:{
        bool log=screen==LOG;
        n=count();
        if(cursor_index>=n)cursor_index=0;
        snprintf(b,sizeof(b),"%u/%u",n?cursor_index+1:0,n);
        title(log?"APRS LOG":kind==APRS_INBOX?"INBOX":"SENT",b);
        if(!n)tiny(log?"NO PACKETS":"EMPTY",0,16);
        for(uint8_t i=cursor_index/4*4,y=UI_GOGU_CONTENT_ROW_Y(0);i<n&&y<46;i++,y+=9){
            uint32_t stamp;
            if(log){
                APRS_LogRecord r;APRS_PacketInfo info;
                if(!APRS_PacketLogRead(i,&r)||!APRS_DecodePacket(&r.frame,&info))continue;
                snprintf(b,sizeof(b),"%s%d",info.from,r.rssi_dbm);
                stamp=APRS_PacketLogTime(&r);
            }else{
                if(APRS_StoreGet(kind,i,&m))snprintf(b,sizeof(b),"%c %s",kind==APRS_SENT&&m.status<5?delivery[m.status]:m.unread?'*':' ',m.peer);
                else snprintf(b,sizeof(b),"%u EMPTY",i+1);
                stamp=APRS_StoreTime(kind,i);
            }
            row(b,stamp,y,i==cursor_index);
        }
        footer("READ",log?NULL:"F:DEL","EXIT");break;
    }
    case DETAIL:
        if(!selected_sms(&m)){expired(LIST);break;}
        snprintf(b,sizeof(b),"%u/%u",cursor_index+1,count());title(kind==APRS_INBOX?"READ":"SENT",b);
        snprintf(b,sizeof(b),"%s: %s",kind==APRS_INBOX?"FROM":"TO",m.peer);tiny(b,0,11);
        if(kind==APRS_SENT&&m.status<5){b[0]=delivery[m.status];b[1]=0;tiny(b,56,11);}
        detail_time(APRS_StoreTime(kind,cursor_index));
        wrap(m.text,strlen(m.text),true,false);
        footer(kind==APRS_INBOX?"REPLY":"RESEND","F:DEL","EXIT");break;
    case TO:
        draw_edit("TO",to,true);
        footer("NEXT","F:DEL","EXIT");break;
    case TEXT:
        draw_edit("COMPOSE",body,false);footer("SEND","F:DEL","EXIT");break;
    case PACKET:draw_log_packet(false);break;
    case SETTING:
        draw_edit("COMMENT",body,false);
        footer("SAVE","F:DEL","EXIT");break;
    }
    APRS_ServiceDrawSendNotice(false);UI_DisplayUnlockKeyboard(0);ST7565_BlitFullScreen();
}
void APRS_UI_Tick(void)
{
    if(gScreenToDisplay!=DISPLAY_APRS)return;
    if(screen==TO||screen==TEXT||screen==SETTING){if(TEXT_INPUT_Tick(&editor))refresh();}
}
void APRS_UI_Tick500ms(void)
{
    if(gScreenToDisplay==DISPLAY_APRS&&(screen==LIST||screen==DETAIL||screen==LOG||screen==PACKET))refresh();
}
void APRS_UI_Keys(KEY_Code_t k,bool pressed,bool held)
{
    if(k==KEY_F){if(held){if(pressed)COMMON_KeypadLockToggle();return;}if(pressed)return;pressed=true;}
    if(k==KEY_PTT){GENERIC_Key_PTT(pressed);return;}if(k==KEY_SIDE1||k==KEY_SIDE2)return;
    bool editing=screen==TO||screen==TEXT||screen==SETTING;
    if(editing&&k<=KEY_9){if(pressed&&!held){notice=NULL;held_digit=false;return;}if(pressed&&held){if(!held_digit){TEXT_INPUT_HandleLongKey(&editor,k);held_digit=true;refresh();}return;}if(!pressed){if(!held_digit)TEXT_INPUT_HandleKey(&editor,k);held_digit=false;refresh();}return;}
    if(!pressed||(held&&(editing||screen==HOME||(k!=KEY_UP&&k!=KEY_DOWN))))return;
    notice=NULL;refresh();
    switch(screen){
    case HOME:
        if(k==KEY_EXIT){leave();return;}if(k==KEY_UP||k==KEY_DOWN)nav(k,4,&home);
        else if(k==KEY_MENU){if(home==1)compose("","");else{kind=home==0?APRS_INBOX:APRS_SENT;cursor_index=0;open(home==3?LOG:LIST);}}
        break;
    case LIST:case LOG:
        if(k==KEY_EXIT){open(HOME);break;}if(k==KEY_UP||k==KEY_DOWN){nav(k,count(),&cursor_index);break;}
        if(k==KEY_MENU&&count()){if(screen==LOG){APRS_LogRecord r;raw_view=false;select_packet(&r);break;}APRS_Message m;
            bool exists=APRS_StoreGet(kind,cursor_index,&m);
            if(exists)read_sms(&m);}
        else if(k==KEY_F&&screen==LIST&&count()){APRS_Message m={0};if(APRS_StorePut(kind,cursor_index,&m)){APRS_ServiceRefreshUnread();if(cursor_index&&cursor_index>=count())cursor_index--;}else notice="STORE ERR";}
        break;
    case DETAIL:
        if(k==KEY_EXIT)open(LIST);
        else if(k==KEY_UP||k==KEY_DOWN){
            APRS_Message m;if(!selected_sms(&m)){expired(LIST);break;}nav(k,count(),&cursor_index);
            if(APRS_StoreGet(kind,cursor_index,&m))read_sms(&m);
        }else if(k==KEY_MENU){APRS_Message m={0};if(selected_sms(&m))compose(m.peer,kind==APRS_SENT?m.text:"");}
        else if(k==KEY_F){APRS_Message m={0};if(selected_sms(&m)){m.used=false;if(APRS_StorePut(kind,cursor_index,&m)){APRS_ServiceRefreshUnread();if(cursor_index&&cursor_index>=count())cursor_index--;open(LIST);}}}
        break;
    case PACKET:
        if(k==KEY_1)open_geonav();
        else if(k==KEY_EXIT)open(LOG);
        else if(k==KEY_STAR){raw_view=!raw_view;page=0;packet_pages=1;}
        else if(k==KEY_F)nav(KEY_DOWN,packet_pages,&page);
        else if(k==KEY_MENU)log_reply();
        else if(k==KEY_UP||k==KEY_DOWN){APRS_LogRecord r;if(!selected_packet(&r)){expired(LOG);break;}
            nav(k,count(),&cursor_index);select_packet(&r);}
        break;
    case TO:
        if(k==KEY_EXIT){open(HOME);break;}if(k==KEY_MENU){char normalized[10];TEXT_INPUT_Commit(&editor);if(APRS_NormalizeAddress(to,normalized)){strcpy(to,normalized);open(TEXT);edit_start(body,67,0);}else notice="INVALID";break;}TEXT_INPUT_HandleKey(&editor,k);break;
    case TEXT:
        if(k==KEY_EXIT){finish_compose();break;}if(k==KEY_MENU){TEXT_INPUT_Commit(&editor);if(APRS_ServiceSend(to,body)){
            reply_from_log=false;home=2;kind=APRS_SENT;cursor_index=0;open(LIST);
        }break;}TEXT_INPUT_HandleKey(&editor,k);break;
    case SETTING:
        if(k==KEY_EXIT){leave();break;}
        if(k==KEY_MENU){TEXT_INPUT_Commit(&editor);save_setting();break;}
        TEXT_INPUT_HandleKey(&editor,k);break;
    }
}
