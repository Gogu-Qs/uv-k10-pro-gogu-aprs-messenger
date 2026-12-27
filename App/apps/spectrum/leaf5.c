/* K10 entry, restore and migration of the older paged Spectrum profile. */
#include "spectrum_app.h"
static const uint8_t regs[]={0x30,0x37,0x3d,0x43,0x47,0x48,0x7e,0x31,0x71,0x13,0x3f};
bool sp_life(spectrum_state_t *s,bool entering)
{
    const app_api_t *a=s->A;
    uint8_t c[8];sp_memzero(c,sizeof c);
    if(!entering){
        if(!s->mr.active && (s->preferred!=s->saved_step || s->settings.step_count!=s->saved_count)){
            c[0]='S'; c[1]='K'; c[2]=s->preferred; c[3]=s->settings.step_count;
            a->cfg_save(c,sizeof c);
        }
        for(unsigned i=1;i<sizeof regs;i++) a->bk_write(regs[i],s->saved_regs[i]);
        a->bk_write(0x30,s->saved_regs[0]);
        return true;
    }
    if(a->radio_ctl(APP_RADIO_INFO,0,&s->radio)!=0 || !a->sys_storage_read) return false;
    for(unsigned i=0;i<sizeof regs;i++) s->saved_regs[i]=a->bk_read(regs[i]);
    s->initial_f=s->current_f=s->last_f=a->rx_freq();
    s->settings.modulation=s->radio.modulation;
    s->preferred=12; s->settings.step_count=2;
    a->cfg_load(c,sizeof c);
    if(c[0]=='S'&&c[1]=='K'&&c[2]<15&&c[3]<=5){
        s->preferred=c[2];s->settings.step_count=c[3];
    }else{
        uint8_t old=c[2];
        if(c[0]!='S'||c[1]!='P') a->sys_storage_read(0xA148,&old,1);
        if(old<240){s->preferred=old>>4;s->settings.step_count=3-((old>>2)&3);}
    }
    s->saved_count=s->settings.step_count;
    s->settings.step_index=s->saved_step=s->preferred;
    uint8_t vfo,nfm,en;
    a->sys_storage_read(0xA0C3,&vfo,1);
    a->sys_storage_read(0xA010+(vfo==1?6:0),&s->origin,2);
    a->sys_storage_read(0xA00E,&nfm,1);
    a->sys_storage_read(0xA155,&en,1);
    s->gap=en==0; s->narrow=nfm!=255 && (nfm&2);
    app_beam_channel_t info;sp_memzero(&info,sizeof info);
    if(a->beam_get) a->beam_get(&info);
    s->settings.listen_bw=s->origin_bw=sp_bw(s,info.channel_bandwidth);
    s->mr.list=APP_MR_EVERY;
    if(!s->radio.scan_start && s->origin<APP_MR_COUNT){
        app_mr_channel_t ch;
        int list=a->mr(APP_MR_READ,s->origin,&ch);
        if(list>=0 && (ch.rx_frequency==s->initial_f || info.frequency_reverse)){
            s->mr.list=list; s->start_mr=true;
        }
    }
    s->key_prev=APP_KEY_INVALID;
    s->running=true;s->listening=true;
    sp_toggle_rx(false);
    a->bk_write(0x31,s->saved_regs[7]&~2u);
    sp_reset(s);a->backlight_on();
    return true;
}
