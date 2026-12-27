/* Local list membership. OFF includes excluded channels, ALL does not. */
#include "spectrum_app.h"
static void fill(spectrum_state_t *s,uint8_t list)
{
    sp_memory_t *m=&s->mr;
    uint8_t attr[64];
    m->count=0;m->available=1;
    sp_memzero(m->bits,sizeof m->bits);
    for(unsigned i=0;i<APP_MR_COUNT;i++){
        if(!(i%32)) s->A->sys_storage_read(0x8000+2*i,attr,sizeof attr);
        uint8_t flags=attr[2*(i%32)];
        if((flags&7)==7)continue;
        app_mr_channel_t ch;
        int l=s->A->mr(APP_MR_READ,i,&ch);
        if(l<0 || l>(int)APP_MR_EVERY || ch.rx_frequency<s->radio.f_min ||
           ch.rx_frequency>s->radio.f_max || sp_gap(s,ch.rx_frequency))continue;
        if(flags&128) l=0;
        if(l)m->available|=(1u<<l)|(1u<<APP_MR_EVERY);
        if(list && (!l || (list!=APP_MR_EVERY && l!=list && l!=APP_MR_EVERY)))continue;
        if(!m->count || (i==s->origin && !m->active)){
            s->ordinal=m->count;m->channel=i;
        }
        m->count++;
        m->bits[i/8]|=1u<<(i%8);
    }
}
void sp_memory_key(spectrum_state_t *s,uint8_t key,bool held)
{
    if(held||s->radio.scan_start)return;
    sp_memory_t *m=&s->mr;
    if(m->active && key==APP_KEY_MENU){
        sp_toggle_rx(false);
        m->active=false;
        s->current_f=s->last_f;
    }else{
        uint8_t list=m->list;
        if(key==APP_KEY_4){
            do list=list==0?APP_MR_EVERY:list==APP_MR_EVERY?1:(list+1)%APP_MR_EVERY;
            while(!(m->available&(1u<<list)));
        }
        for(;;){
            fill(s,list);
            if(m->count)break;
            if(!list)return;
            list=list==APP_MR_EVERY?0:APP_MR_EVERY;
        }
        sp_toggle_rx(false);
        if(!m->active)s->fixed_bw=false;
        m->active=true;m->list=list;
        app_beam_channel_t ch;
        if(s->A->mr(APP_MR_READ_FULL,m->channel,&ch)>=0){
            s->last_f=ch.rx_frequency;
            if(ch.modulation<s->radio.modulation_count)s->settings.modulation=ch.modulation;
            if(!s->fixed_bw)s->settings.listen_bw=sp_bw(s,ch.channel_bandwidth);
            sp_memcpy(s->channel_name,ch.name,sizeof s->channel_name);
            s->channel_name[10]=0;
        }
    }
    s->channel_f=0;
    sp_reset(s);
}
