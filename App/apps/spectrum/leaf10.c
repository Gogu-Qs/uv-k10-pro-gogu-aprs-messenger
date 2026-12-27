/* Window geometry: an anchor survives step/count changes at the band edges. */
#include "spectrum_app.h"
void sp_geometry(spectrum_state_t *s)
{
    const uint32_t lo=s->radio.f_min,hi=s->radio.f_max;
    s->range_stride=1;s->settings.step_index=s->preferred;
    if(s->mr.active){
        s->scan.count=s->mr.count;
        s->window=s->last_f;
    }else if(s->radio.scan_start){
        s->window=sp_clamp(s->radio.scan_start,lo,hi);
        s->radio.scan_stop=sp_clamp(s->radio.scan_stop,s->window,hi);
        s->last_f=s->window;
        uint32_t span=s->radio.scan_stop-s->window;
        for(;;){
            uint32_t n=1+(sp_step()==833?(span*3+2)/2500:span/sp_step());
            if(n<=512 || s->settings.step_index==14){
                s->range_stride=1+(n-1)/512;
                s->scan.count=1+(n-1)/s->range_stride;
                break;
            }
            s->settings.step_index++;
        }
    }else{
        s->scan.count=16u<<s->settings.step_count;
        uint32_t span=sp_offset(s->scan.count),start=lo,end=hi;
        s->current_f=sp_clamp(s->current_f,lo,hi);
        if(s->gap){
            if(s->current_f<37500000u)end=34999999u;
            else start=40000000u;
        }
        uint32_t last=sp_offset(s->scan.count-1);
        s->window=sp_clamp((int32_t)s->current_f-(int32_t)(span/2),start,end-last);
        if(s->gap && end==34999999u && s->window==end-last)
            s->window=35000000u-span;
        s->last_f=s->current_f;
        if(!s->settings.move_step)s->settings.move_step=span/2;
        if(sp_step()==833)s->settings.move_step=((s->settings.move_step+1250)/2500)*2500;
    }
    s->scan.step=sp_step();
    s->scan.i=0;s->scan.rssi=0;
    s->scan.rssi_min=SP_RSSI_INVALID;
    s->interlace_stride=(s->scan.count+127u)/128u;
    s->interlace_phase=0;
    s->scan_forward=true;s->seek=false;s->resume_dir=0;
    s->mr.done=0;s->mr.calibrate=true;s->mr.profile=false;
    sp_memzero(s->candidate,sizeof s->candidate);
    sp_memzero(s->noise,sizeof s->noise);
    sp_memzero(&s->peak,sizeof s->peak);
    sp_memzero(s->rssi_history,sizeof s->rssi_history);
    sp_memzero(s->blacklist,sizeof s->blacklist);
    sp_memset(s->peak_y,SP_PEAK_NONE,sizeof s->peak_y);
    sp_memzero(s->peak_age,sizeof s->peak_age);
    s->A->radio_ctl(APP_RADIO_MODULATION,s->mr.active?0:s->settings.modulation,NULL);
    s->listening=true;sp_toggle_rx(false);
    s->scan_reg30=s->A->bk_read(0x30)&~(1u<<9);
    s->rearm_scan=false;sp_text_changed();
}
