/* Interleaved sampler shared by memory, range and VFO. No flash writes. */
#include "spectrum_app.h"
static unsigned band(uint32_t f)
{
    const uint16_t mhz=f/100000;
    return mhz<108?1:mhz<137?2:mhz<174?3:mhz<350?4:mhz<400?5:mhz<470?6:7;
}
static void accumulate(spectrum_state_t *s,unsigned k,unsigned r)
{
    s->noise[k].sum+=r;
    s->noise[k].count++;
    if(r>s->noise[k].high)s->noise[k].high=r;
}
/* Cursor wraps list positions, not channel numbers. */
static uint16_t locate(spectrum_state_t *s,unsigned pos)
{
    sp_memory_t *m=&s->mr;
    unsigned i=m->index;
    if(!m->done){i=0;m->done=1;
        while(!(m->bits[i/8]&(1u<<(i%8))))i++;
    }
    unsigned dist=(pos+m->count+1-m->done)%m->count;
    int d=1;
    if(dist>m->count/2){ d=-1; dist=m->count-dist; }
    while(dist--){
        do i=(i+d)&(APP_MR_COUNT-1); while(!(m->bits[i/8]&(1u<<(i%8))));
    }
    m->done=pos+1;m->index=i;
    return i;
}
bool sp_sample_tick(spectrum_state_t *s)
{
    const unsigned n=s->scan.count;
    if(!n)return false;
    if(s->mr.profile){
        s->A->radio_ctl(APP_RADIO_MODULATION,s->mr.active?0:s->settings.modulation,NULL);
        s->listening=true; sp_toggle_rx(false);s->mr.profile=false;
    }
    unsigned i=s->scan.i;
    unsigned ch=s->mr.active?locate(s,i):i;
    uint32_t f;
    if(s->mr.active){
        app_mr_channel_t row;
        if(s->A->mr(APP_MR_READ,ch,&row)<0){s->running=false;return false;}
        f=row.rx_frequency;
    }else f=sp_start()+sp_offset(i);
    bool take=!sp_gap(s,f);
    for(unsigned j=0;j<SP_BLACKLIST_LEN;j++)if(s->blacklist[j]==ch+1)take=false;
    if(s->seek && i==s->seek_from)take=false;
    if(take){
        s->scan.f=f;
        if(!s->measured_f || (f<28000000u)!=(s->measured_f<28000000u))s->A->radio_ctl(APP_RADIO_RX_PATH,f,NULL);
        s->measured_f=f;
        s->A->bk_write(0x38,f);s->A->bk_write(0x39,f>>16);
        s->A->bk_write(0x30,0);s->A->bk_write(0x30,s->scan_reg30);
        sp_measure();
        unsigned r=s->scan.rssi;
        if(s->mr.calibrate){
            accumulate(s,0,r);
            if(s->mr.active||s->radio.scan_start)accumulate(s,band(f),r);
            if(r<s->scan.rssi_min)s->scan.rssi_min=r;
        }
        unsigned k=r>s->candidate[0].rssi?0:1;
        if(!k)s->candidate[1]=s->candidate[0];
        if(r>s->candidate[k].rssi){
            s->candidate[k].rssi=r;s->candidate[k].f=f;
            s->candidate[k].i=i;s->candidate[k].ch=ch;
        }
    }
    if(s->seek){
        s->scan.i=(i+(s->scan_forward?1:n-1))%n;
        if(s->scan.i==s->seek_from){s->seek=false;s->scan.i=0;s->interlace_phase=0;s->scan_forward=true;return true;}
        return s->candidate[0].rssi>=s->settings.trigger+4;
    }
    unsigned stride=s->interlace_stride;
    if(stride>1){
        if(i+stride<n){s->scan.i=i+stride;return false;}
        s->interlace_phase=(s->interlace_phase+1)%stride;
        s->scan.i=s->interlace_phase;
        if(s->mr.calibrate && s->interlace_phase)return false;
    }else{
        if(s->scan_forward && i+1<n){s->scan.i++;return false;}
        if(!s->scan_forward && i){s->scan.i--;return false;}
        s->scan_forward=!s->scan_forward;
    }
    return true;
}
