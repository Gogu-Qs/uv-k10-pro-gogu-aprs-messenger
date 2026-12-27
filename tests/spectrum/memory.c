#include "root_host.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int lists[1024], selected=-1,excluded=-1;
static uint8_t fb[7][128],status[128],assets[512],used[56][128];
static unsigned strong,staged;
static spectrum_state_t state;
static int mr(uint8_t op,uint16_t i,void *out){
    assert(i<1024);
    if(op==APP_MR_STAGE){selected=i;return 0;}
    if(op==APP_MR_LIST_NAME){strcpy(out,"LONG");return 4;}
    if(lists[i]<0)return -1;
    if(op==APP_MR_READ_FULL){
        app_beam_channel_t *p=out;
        *p=(app_beam_channel_t){.rx_frequency=14400000+i,.modulation=1,.channel_bandwidth=2};
        strcpy(p->name,"ABCDEFGHIJ");
    }else{
        app_mr_channel_t *p=out;p->rx_frequency=14400000+i;strcpy(p->name,"ABCDEFGHIJ");
    }
    return lists[i];
}
static void storage(uint32_t off,void *buf,uint32_t n){
    memset(buf,0,n);
    for(unsigned j=0;j<n;j++)if(off+j==0x8000+2*excluded)((uint8_t*)buf)[j]=128;
}
static int32_t radio(uint8_t op,uint32_t arg,void *p){
    if(op==APP_RADIO_RSSI_SAMPLE)*(uint16_t*)p=SP->measured_f==strong?180:80;
    return 0;
}
static bool load(uint8_t id){return id<SP_LEAF_COUNT;}
static void noop(void){}
static void page(uint8_t p){}
static void clear(void){memset(fb,0,sizeof fb);memset(used,0,sizeof used);}
static void clearstatus(void){memset(status,0,128);}
static void battery(void){memset(status+83,7,28);memset(status+111,9,17);}
static void write_reg(uint8_t reg,uint16_t v){}
static uint16_t read_reg(uint8_t reg){return 0;}
static void beam(app_beam_channel_t *p){memset(p,0,sizeof *p);}
static bool stage(const app_beam_channel_t *p){staged=p->rx_frequency;return true;}
static char *num(char *p,uint32_t u){return p+snprintf(p,12,"%u",u);}
static char *snum(char *p,int32_t i){return p+snprintf(p,12,"%d",i);}
static uint16_t asset(uint16_t off,void *p,uint16_t n){memcpy(p,assets+off,n);return n;}
static int8_t nav(uint8_t k){return k==APP_KEY_UP?1:-1;}
/* Use the full font cells, including spacing. Intersections fail the test. */
static void reserve(unsigned x,unsigned y,unsigned w,unsigned h){
    assert(x+w<=128 && y+h<=56);
    for(unsigned j=y;j<y+h;j++)for(unsigned i=x;i<x+w;i++)assert(!used[j][i]++);
}
static void normal(const char *b,uint8_t x,uint8_t end,uint8_t line){
    unsigned w=strlen(b)*7;
    if(end>x){assert(w<=end-x+1);x+=(end-x+1-w)/2;reserve(x,line*8,w,8);}
    else assert(w<=70);
    memset(fb[line]+x,3,w);
}
static void tiny(const char *b,uint8_t x,uint8_t y,bool bar,bool fill){
    unsigned w=strlen(b)*4;
    if(bar){assert(w<=40);memset(status,1,w);}
    else reserve(x,y,w,6);
}
static const app_api_t api={
    .mr=mr,.sys_storage_read=storage,.radio_ctl=radio,.bk_read=read_reg,.bk_write=write_reg,
    .leaf_load=load,.backlight_on=noop,.print_normal=normal,.print_tiny=tiny,.fb=fb,
    .status_line=status,.status_clear=clearstatus,.draw_battery=battery,.battery_sample=noop,
    .blit_page=page,.append_u32=num,.append_i32=snum,.asset_read=asset,.display_clear=clear,
    .beam_get=beam,.vfo_stage=stage,.nav_dir=nav
};
static void init(void){
    SP=&state;memset(SP,0,sizeof *SP);SP->A=&api;SP->running=true;
    SP->radio.f_min=1800000;SP->radio.f_max=130000000;SP->radio.modulation_count=5;
    SP->preferred=12;SP->current_f=123456789;SP->origin=1023;SP->mr.list=APP_MR_EVERY;
    sp_reset(SP);sp_geometry(SP);
}
static void sweep(void){
    bool seen[1024]={0};
    unsigned n=SP->scan.count;
    for(unsigned i=0;i<n;i++){
        unsigned j=SP->scan.i;assert(j<n&&!seen[j]);seen[j]=true;
        assert(sp_sample_tick(SP)==(i==n-1));
    }
    sp_decide(SP);
}
static void select_twice(void){
    handle_key(APP_KEY_PTT,false);assert(SP->view==SP_VIEW_STILL);
    SP->key_prev=APP_KEY_PTT;handle_key(APP_KEY_INVALID,false);assert(SP->running);
    handle_key(APP_KEY_PTT,false);handle_key(APP_KEY_INVALID,false);assert(!SP->running);
}
int main(void){
    FILE *f=fopen("spectrum_assets.bin","rb");assert(f&&fread(assets,1,sizeof assets,f));fclose(f);
    init();memset(lists,-1,sizeof lists);
    handle_key(APP_KEY_MENU,false);assert(!SP->mr.active);
    lists[5]=2;lists[9]=0;lists[1023]=24;excluded=1023;
    handle_key(APP_KEY_K10_VM,false);assert(SP->mr.count==1);sp_geometry(SP);sweep();
    handle_key(4,false);assert(SP->mr.list==2);handle_key(4,false);assert(!SP->mr.list&&SP->mr.count==3);
    handle_key(APP_KEY_MENU,false);assert(!SP->mr.active);
    init();excluded=-1;strong=14401023;
    for(int i=0;i<1024;i++)lists[i]=24;
    handle_key(APP_KEY_MENU,false);sp_geometry(SP);assert(sp_steps()==1024);sweep();
    assert(SP->listening&&SP->mr.channel==1023);
    SP->scan.rssi=2;SP->settings.trigger=4;SP->light=1;sp_status(SP);
    for(int i=0;i<128;i++)assert(status[i]==(i<40?1:i==40?0:i<110?3:i==110?0:9));
    SP->mr.list=24;SP->last_f=123456789;SP->measured_f=SP->last_f;
    sp_text_update(SP);sp_curve_render(SP);sp_still_render(SP);
    select_twice();assert(selected==1023);
    init();
    for(int i=0;i<6;i++){
        assert(sp_steps()==(16<<i));sweep();sp_text_update(SP);sp_curve_render(SP);
        handle_key(4,false);sp_geometry(SP);
    }
    assert(sp_steps()==16);
    SP->preferred=7;sp_geometry(SP);assert(sp_offset(3)==2500);
    SP->radio.scan_start=1800000;SP->radio.scan_stop=130000000;sp_geometry(SP);
    assert(sp_steps()<=512&&sp_start()+sp_offset(sp_steps()-1)<=sp_end());
    sweep();sp_text_update(SP);sp_curve_render(SP);
    init();handle_key(5,false);
    unsigned uhf[]={4,6,2,3,0,0};
    for(unsigned i=0;i<6;i++)handle_key(uhf[i],false);
    assert(SP->current_f==46230000);
    init();SP->last_f=14500000;handle_key(5,false);
    unsigned digits[]={1,4,5,5,0,0};
    for(unsigned i=0;i<6;i++)handle_key(digits[i],false);
    assert(SP->current_f==14550000);sp_geometry(SP);strong=14550000;sweep();
    assert(SP->listening);select_twice();assert(staged==strong);
    puts("PASS VFO, MR, 512 samples, 1024 channels, PTT, layout and battery");
}
