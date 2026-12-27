/* Compact APRS position/Weather/message rendering helpers.
 * Included by aprs_ui.c, uses the resident font/symbol drawing routines.
 * No new static RAM, no writes to the APRS vault and no RF/ADC access. */
#include "aprs_view_assets.h"

/* Same fixed-point navigation as GeoNav (centi-arcseconds, whole-degree
 * cosine table, equirectangular radio-range approximation). */
static uint32_t view_abs(int32_t x){return x<0?(uint32_t)-x:(uint32_t)x;}
static uint32_t view_sqrt(uint32_t n)
{
    uint32_t root=0,bit=1u<<30;
    while(bit>n)bit>>=2;
    while(bit){if(n>=root+bit){n-=root+bit;root=(root>>1)+bit;}else root>>=1;bit>>=2;}
    return root;
}
static int32_t view_cosine(uint16_t d)
{
    uint16_t c; FW_ASSETS_Read(view_cos+d,&c,sizeof(c));return c;
}
static bool view_home(int32_t *lat,int32_t *lon)
{
    if(!APRS_PositionValid(&gAprsSettings))return false;
    const uint8_t *d=gAprsSettings.position;
    int32_t a=(d[0]*10+d[1])*360000L+(d[2]*1000+d[3]*100+d[4]*10+d[5])*60L;
    int32_t b=(d[6]*100+d[7]*10+d[8])*360000L+(d[9]*1000+d[10]*100+d[11]*10+d[12])*60L;
    *lat=gAprsSettings.hemisphere&1?-a:a;*lon=gAprsSettings.hemisphere&2?-b:b;return true;
}
static bool view_navigation(const geonav_handoff_t *target,uint32_t *metres,uint16_t *heading)
{
    int32_t lat,lon;
    if(!view_home(&lat,&lon))return false;
    int32_t n=target->lat_cas-lat,e=target->lon_cas-lon;
    if(e>64800000L)e-=129600000L;else if(e<-64800000L)e+=129600000L;
    uint16_t deg=(view_abs(lat/2+target->lat_cas/2)+180000u)/360000u;
    uint32_t unit=1;while(view_abs(n)/unit>30000||view_abs(e)/unit>30000)unit*=10;
    n/=(int32_t)unit;e/=(int32_t)unit;e=e*view_cosine(deg)/1000;
    uint32_t an=view_abs(n),ae=view_abs(e),mn=an<ae?an:ae,mx=an>ae?an:ae;
    uint32_t t=mx?(mn<<12)/mx:0;
    uint32_t a=(450u*t+((156u*t*(4096u-t))>>12)+2048u)>>12;
    if(ae>an)a=900-a;
    if(n<0)a=1800-a;
    if(e<0)a=3600-a;
    *heading=((a+5)/10)%360;
    uint32_t cas=view_sqrt(an*an+ae*ae)*unit;
    *metres=(cas/450u)*139u+((cas%450u)*139u+225u)/450u;
    return true;
}
/* Page-packed LCD artwork in external assets. The precomputed filled arrows
 * leave the cardinal letters clear and work even at very small resolution. */
static void view_bitmap(const uint8_t *src,uint8_t w,uint8_t pages,uint8_t sx,uint8_t sy)
{
    uint8_t col[25];
    for(uint8_t page=0;page<pages;page++){
        FW_ASSETS_Read(src+page*w,col,w);
        for(uint8_t x=0;x<w;x++)for(uint8_t bit=0;bit<8;bit++)
            if(col[x]&(1u<<bit))UI_DrawPixelBuffer(gFrameBuffer,sx+x,sy+page*8+bit,true);
    }
}
static void view_compass(uint8_t direction)
{
    view_bitmap(view_dial,25,3,103,24);
    view_bitmap(view_arrows+direction*30u,15,2,108,27);
}
static void view_coord(char *b,int32_t value,bool lon)
{
    uint32_t v=(view_abs(value)+30)/60; /* nearest 1/100 minute */
    snprintf(b,16,lon?"LON %c%03u %02u.%02u'":"LAT %c%02u %02u.%02u'",
             value<0?(lon?'W':'S'):(lon?'E':'N'),(unsigned)(v/6000),(unsigned)(v/100%60),(unsigned)(v%100));
}
static APRS_SIZE_OPT void view_position(const geonav_handoff_t *target,const uint8_t *p,bool mic,
                           const uint8_t *end,char *b,bool preview)
{
    /* Five packet rows on the read screen: 11,18,25,32,39. Even a 6-pixel
       descender has a clear pixel before the next row and the separator. */
    view_coord(b,target->lat_cas,false);b[14]=' ';
    view_coord(b+15,target->lon_cas,true);tiny(b,0,18);
    uint32_t metres;uint16_t heading;
    bool nav=view_navigation(target,&metres,&heading);
    if(nav){
        if(metres<1000)snprintf(b,34,"%um",(unsigned)metres);
        else if(metres<100000)snprintf(b,34,"%u.%ukm",(unsigned)(metres/1000),(unsigned)(metres/100%10));
        else snprintf(b,34,"%ukm",(unsigned)((metres+500)/1000));
        UI_PrintStringSmallBold(b,0,0,3);
        uint8_t direction=((heading*16u+180u)/360u)&15u;
        char label[4];FW_ASSETS_ReadStr(label,view_directions[direction],4);
        snprintf(b,34,"%03u",(unsigned)heading);
        {
            UI_PrintStringSmallBold(b,49,0,3);
            tiny(label,74,25);
            UI_DrawPixelBuffer(gFrameBuffer,71,24,true);
            UI_DrawPixelBuffer(gFrameBuffer,70,25,true);
            UI_DrawPixelBuffer(gFrameBuffer,72,25,true);
            UI_DrawPixelBuffer(gFrameBuffer,71,26,true);
        }
        view_compass(direction);
    }else tiny("QTH NOT SET",0,25);
    if(p){
        bool c=!mic&&compressed_position(p);
        symbol_preview(p[mic?7:c?0:8],p[mic?6:c?9:18],nav?86:112,24);
        const uint8_t *comment=p+(mic?8:c?13:19);
        uint8_t rows=preview?3:2;
        for(uint8_t i=0;i<rows&&comment<end;i++){
            unsigned width=i==2?32:nav?21:27,n=end-comment;
            if(n>width)n=width;
            memcpy(b,comment,n);b[n]=0;
            tiny(b,0,32+i*7);comment+=n;
        }
    }
}
static int view_digits(const uint8_t *p,unsigned n)
{
    int v=0;while(n--){if(*p<'0'||*p>'9')return -1;v=v*10+*p++-'0';}return v;
}
typedef struct {int16_t temp,humidity,wind,dir;uint16_t pressure;uint8_t flags;} ViewWX;
enum {WX_TEMP=1,WX_HUM=2,WX_WIND=4,WX_DIR=8,WX_PRESS=16};
/* Only recognize complete fields at the beginning of the weather report.
 * '...' and spaces are missing data. Do not scan free-text comments. */
static bool view_weather_parse(const uint8_t *p,const uint8_t *end,ViewWX *w)
{
    memset(w,0,sizeof(*w));
    if(end-p>=7&&p[3]=='/'){
        int d=view_digits(p,3),s=view_digits(p+4,3);
        if(d>=0&&d<=360){w->dir=d;w->flags|=WX_DIR;}
        if(s>=0){w->wind=(s*1609+500)/1000;w->flags|=WX_WIND;}
        p+=7;
    }
    while(p<end){
        uint8_t tag=*p++,n;
        switch(tag){case 'h':n=2;break;case 'b':n=5;break;
        case 'c':case 's':case 'g':case 't':case 'r':case 'p':case 'P':case 'L':case 'l':n=3;break;
        default:return w->flags!=0;}
        if(end-p<n)break;
        bool neg=tag=='t'&&p[0]=='-';
        int v=view_digits(p+neg,n-neg);p+=n;
        if(v<0)continue;
        if(neg)v=-v;
        switch(tag){
        case 't':{int t=(v-32)*50;w->temp=(t+(t<0?-4:4))/9;w->flags|=WX_TEMP;break;}
        case 'h':w->humidity=v?v:100;w->flags|=WX_HUM;break;
        case 'c':if(v<=360){w->dir=v;w->flags|=WX_DIR;}break;
        case 's':w->wind=(v*1609+500)/1000;w->flags|=WX_WIND;break;
        case 'b':if(v>0&&v<=65535){w->pressure=v;w->flags|=WX_PRESS;}break;
        }
    }
    return w->flags!=0;
}
static APRS_SIZE_OPT void view_weather(const ViewWX *w,char *b,uint8_t table,bool preview)
{
    if(w->flags&WX_TEMP){
        unsigned a=view_abs(w->temp);snprintf(b,34,"%s%u.%u C",w->temp<0?"-":"",a/10,a%10);
    }else strcpy(b,"-- C");
    UI_PrintStringSmallBold(b,0,0,3);tiny("TEMP",0,18);
    if(w->flags&WX_HUM)snprintf(b,34,"%u%%",(unsigned)w->humidity);else strcpy(b,"--%");
    UI_PrintStringSmallBold(b,64,0,3);tiny("HUMIDITY",64,18);
    if(w->flags&WX_DIR)snprintf(b,34,"WIND %03u deg",(unsigned)w->dir);else strcpy(b,"WIND");
    tiny(b,0,32);tiny("PRESS",64,32);
    if(w->flags&WX_WIND)snprintf(b,34,"%ukm/h",(unsigned)w->wind);else strcpy(b,"--");
    if(preview)UI_PrintStringSmallBold(b,0,0,5);else tiny(b,0,39);
    if(w->flags&WX_PRESS)snprintf(b,34,"%u.%uhPa",w->pressure/10u,w->pressure%10u);
    else strcpy(b,"--");
    if(preview)UI_PrintStringSmallBold(b,64,0,5);else tiny(b,64,39);
    symbol_preview(table,'_',112,18);
}
