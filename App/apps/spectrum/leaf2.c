/* Spectrum controls shared with the single-frequency view. */
#include "spectrum_app.h"
void sp_key_handle(spectrum_state_t *s,uint8_t key,bool held)
{
    sp_settings_t *p=&s->settings;
    bool mr=s->mr.active,range=s->radio.scan_start!=0;
    switch(key){
    case APP_KEY_3: case APP_KEY_9:
        p->db_max=sp_clamp(p->db_max+(key==APP_KEY_3?5:-5),p->db_min+10,10);
        break;
    case APP_KEY_STAR: case APP_KEY_F:
        if(p->trigger==SP_RSSI_INVALID)return;
        p->trigger=sp_clamp(p->trigger+(key==APP_KEY_STAR?2:-2),2*(p->db_min+160-s->radio.dbm_corr),507);
        if(sp_rssi_dbm(p->trigger+4)>p->db_max)
            p->db_max=sp_clamp(p->db_max+5,p->db_min+10,10);
        break;
    case APP_KEY_SIDE2:
        s->light=(s->light+1)%3;
        if(!s->light)s->A->backlight_on();
        break;
    case APP_KEY_6:
        p->listen_bw=(p->listen_bw+1)%3;
        s->fixed_bw=true;
        if(s->listening)s->A->radio_ctl(APP_RADIO_FILTER,p->listen_bw,NULL);
        break;
    case APP_KEY_0:
        if(mr)return;
        sp_toggle_rx(false);
        if(++p->modulation>=s->radio.modulation_count)p->modulation=0;
        s->A->radio_ctl(APP_RADIO_MODULATION,p->modulation,NULL);
        if(s->view==SP_VIEW_SPECTRUM)sp_reset(s);
        break;
    case APP_KEY_EXIT:s->running=false;return;
    case APP_KEY_MENU:
        if(!held)return;
        s->preferred=12;p->step_count=2;p->move_step=0;
        s->light=0;s->A->backlight_on();
        s->fixed_bw=false;p->listen_bw=s->origin_bw;p->modulation=s->radio.modulation;
        sp_reset(s);break;
    case APP_KEY_SIDE1:{
        if(!s->peak.f)return;
        unsigned i=s->peak.i;
        s->blacklist[s->blacklist_pos]=(mr?s->mr.channel:i)+1;
        s->blacklist_pos=(s->blacklist_pos+1)%SP_BLACKLIST_LEN;
        if(sp_steps()>128)i=i*128/sp_steps();
        s->rssi_history[i]=0;s->peak_y[i]=SP_PEAK_NONE;
        s->peak.f=0;
        sp_memzero(s->candidate,sizeof s->candidate);
        sp_toggle_rx(false);
        break;}
    case APP_KEY_PTT:
        if(!s->peak.f)return;
        s->view=SP_VIEW_STILL;s->menu=0;s->mr.armed=false;
        if(!s->listening){
            sp_set_freq(s->peak.f);
            s->A->radio_ctl(APP_RADIO_MODULATION,p->modulation,NULL);
            s->A->radio_ctl(APP_RADIO_FILTER,p->listen_bw,NULL);
        }
        s->mr.profile=true;
        break;
    case APP_KEY_UP: case APP_KEY_DOWN:{
        int dir=s->A->nav_dir(key);
        if(mr || range || s->listening || s->seek){
            if(s->mr.calibrate || (held && s->seek))return;
            unsigned n=sp_steps();
            sp_toggle_rx(false);
            s->seek=true;s->scan_forward=dir>0;
            s->seek_from=mr?s->ordinal:s->peak.i;
            s->scan.i=(s->seek_from+(dir>0?1:n-1))%n;
            sp_memzero(s->candidate,sizeof s->candidate);
        }else{
            s->current_f=sp_clamp((int)s->current_f+dir*(int)p->move_step,s->radio.f_min,s->radio.f_max);
            if(sp_gap(s,s->current_f))s->current_f=dir>0?40000000:35000000-sp_step();
            sp_reset(s);
        }
        break;}
    default:
        if(mr)return;
        if(key==APP_KEY_1||key==APP_KEY_7){
            unsigned idx=p->step_index;
            do{
                idx=(idx+(key==APP_KEY_1?1:14))%15;
                p->step_index=idx;
            }while(range && idx!=14 && sp_end()-sp_start()>=(sp_step()==833?512*2500/3:512*sp_step()));
            s->preferred=idx;
        }else if(range)return;
        else if(key==APP_KEY_4)p->step_count=(p->step_count+1)%6;
        else if(key==APP_KEY_5){sp_input_start(s);return;}
        else if(key==APP_KEY_2||key==APP_KEY_8){
            unsigned d=sp_step()==833?2500:4*sp_step();
            if(key==APP_KEY_2 && p->move_step<200000)p->move_step+=d;
            if(key==APP_KEY_8 && p->move_step>d)p->move_step-=d;
            sp_text_changed();return;
        }else return;
        p->move_step=0;sp_reset(s);
    }
    sp_text_changed();
}
