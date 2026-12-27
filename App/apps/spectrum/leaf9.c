/* Peak confirmation and noise estimator adapted from KLEANFW v0.5.1. */
#include "spectrum_app.h"
static unsigned estimate(spectrum_state_t *s,unsigned k)
{
    unsigned n=s->noise[k].count;
    return n>1?(s->noise[k].sum-s->noise[k].high)/(n-1):s->noise[k].sum;
}
void sp_decide(spectrum_state_t *s)
{
    if(s->mr.calibrate){
        unsigned noise=estimate(s,0),base=noise;
        if(s->mr.active||s->radio.scan_start){
            base=0;
            for(unsigned k=1;k<8;k++){
                unsigned r=estimate(s,k);
                if(r>base && r<noise+44)base=r;
            }
        }
        if(!base)base=noise;
        int min=sp_rssi_dbm(s->scan.rssi_min)-3;
        int floor=sp_rssi_dbm(noise)-5;
        s->settings.db_min=min<floor?min:floor;
        if(s->settings.db_min>0)s->settings.db_min=0;
        s->settings.db_max=sp_clamp(floor+50,s->settings.db_min+10,10);
        s->settings.trigger=sp_clamp(base+16,0,noise+40);
        s->mr.calibrate=false;
    }
    unsigned k=0;
    bool listen=false;
    for(unsigned j=0;j<2;j++){
        if(!s->candidate[j].f || s->candidate[j].rssi<s->settings.trigger+4)break;
        sp_set_freq(s->candidate[j].f);
        uint16_t r=0;
        s->A->radio_ctl(APP_RADIO_RSSI_SAMPLE,0,&r);
        if(r>=s->settings.trigger+4){k=j;listen=true;break;}
    }
    if(s->candidate[k].f && (!s->seek||listen)){
        s->peak.i=s->candidate[k].i;
        s->last_f=s->peak.f=s->candidate[k].f;
        s->peak.rssi=s->candidate[k].rssi;
        if(s->mr.active){
            s->ordinal=s->peak.i;
            s->mr.channel=s->candidate[k].ch;
            app_beam_channel_t ch;
            if(s->A->mr(APP_MR_READ_FULL,s->mr.channel,&ch)>=0){
                sp_memcpy(s->channel_name,ch.name,10);s->channel_name[10]=0;
                if(ch.modulation<s->radio.modulation_count)s->settings.modulation=ch.modulation;
                if(!s->fixed_bw)s->settings.listen_bw=sp_bw(s,ch.channel_bandwidth);
            }
        }
    }
    if(listen){
        if(s->seek){s->scan.i=s->interlace_phase=0;s->scan_forward=true;}
        s->seek=false;s->scan.rssi=s->peak.rssi;
        if(s->mr.active){
            s->A->radio_ctl(APP_RADIO_MODULATION,s->settings.modulation,NULL);
            s->mr.profile=true;
        }
        sp_toggle_rx(true);
        if(!s->light)s->A->backlight_on();
    }
    sp_memzero(s->candidate,sizeof s->candidate);
    sp_text_changed();
}
