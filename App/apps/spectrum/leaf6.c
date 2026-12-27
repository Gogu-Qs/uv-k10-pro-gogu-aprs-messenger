/* K10 listening. Use the current filter for routine readings. */
#include "spectrum_app.h"
void sp_runtime_listen(spectrum_state_t *s)
{
    static const uint8_t scan_bw[]={88,88,88,88,88,88,88,72,72,8,40,40,40,40,40};
    const app_api_t *a=s->A;
    uint16_t r=a->bk_read(0x67)&511u;
    int level=s->settings.trigger+4;
    bool full=++s->check>=10;
    bool tail=false;
    if(full){
        s->check=0;
        if(a->bk_read(0x0c)&1){
            a->bk_write(2,0);
            tail=(a->bk_read(2)&(1u<<10))!=0;
        }
        s->redraw_status=true;s->redraw=true;
    }
    if(s->view==SP_VIEW_SPECTRUM && !s->monitor &&
       (!s->settings.listen_bw||s->settings.step_index<10) &&
       (s->skip==0 || (full && (r<level+16 || ++s->skip>=100)))){
        uint16_t filter=a->bk_read(0x43),check=0;
        a->bk_write(0x43,scan_bw[s->settings.step_index]);
        a->radio_ctl(APP_RADIO_RSSI_SAMPLE,0,&check);
        a->bk_write(0x43,filter);
        s->delta=(int)check-r;s->skip=1;
    }
    s->scan.rssi=s->peak.rssi=r;
    s->rssi_smooth=s->rssi_smooth?(s->rssi_smooth*3u+r)/4:r;
    int diff=level-((int)r+s->delta);
    s->deep=diff>=8?s->deep+1:0;
    s->drops=((s->drops<<1)|(diff>0))&31;
    unsigned lows=0;
    for(unsigned b=s->drops;b;b>>=1)lows+=b&1;
    if(!s->monitor && (tail || s->deep>=2 || (diff>0&&lows>=4))){
        sp_toggle_rx(false);
        if(s->view==SP_VIEW_SPECTRUM){
            s->peak.f=0;s->peak.i=0;
            s->mr.profile=true;
        }
    }
    s->listen_timer=32;
}
