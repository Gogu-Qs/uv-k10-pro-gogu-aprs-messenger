#include "spectrum_app.h"
static void gain_change(spectrum_state_t *s, int8_t dir)
{
    const uint8_t shift = s->menu == 1u ? 8u : s->menu == 2u ? 5u : 0u;
    const uint8_t mask = s->menu == 1u ? 3u : 7u;
    /* LockAGC first, as SetRegMenuValue: an AGC set-up rewrites REG_13. */
    (void)s->A->radio_ctl(APP_RADIO_AGC, 0u, NULL);
    uint16_t r = s->A->bk_read(0x13u); uint8_t v = (uint8_t)((r >> shift) & mask);
    if (dir > 0 && v < mask) v++;
    if (dir < 0 && v) v--;
    r = (uint16_t)((r & ~(mask << shift)) | ((uint16_t)v << shift));
    s->A->bk_write(0x13u, r);
    s->lock_agc = false; s->redraw = true;
}

static void select_peak(spectrum_state_t *s)
{
    if(s->mr.active){
        if(s->A->mr(APP_MR_STAGE,s->mr.channel,NULL)==0)s->running=false;
    }else if(s->A->vfo_stage && s->A->beam_get){
        app_beam_channel_t ch;
        s->A->beam_get(&ch);
        ch.rx_frequency=s->measured_f;
        ch.frequency_reverse=ch.tx_offset_direction=ch.tx_offset_frequency=0;
        ch.rx_code=ch.tx_code=ch.rx_codetype=ch.tx_codetype=0;
        ch.scrambling_type=ch.dtmf_ptt_id_mode=0;
        ch.modulation=s->settings.modulation;
        ch.channel_bandwidth=s->settings.listen_bw!=0;
        sp_memzero(ch.name,sizeof ch.name);
        if(s->A->vfo_stage(&ch))s->running=false;
    }
}

static void input(spectrum_state_t *s,uint8_t key)
{
    bool ghz=(s->previous_view==SP_VIEW_STILL?s->measured_f:s->last_f)>=100000000;
    if(!s->input_len && key>=2 && key<=9)s->input_dot=3;
    unsigned n=s->input_dot+3;
    if(key==APP_KEY_EXIT){
        if(s->input_len){if(!--s->input_len && ghz)s->input_dot=4;}
        else s->view=s->previous_view;
    }else if(key==APP_KEY_MENU || key<=APP_KEY_9){
        if(key!=APP_KEY_MENU)s->input_digits[s->input_len++]=key;
        if(s->input_len==n || key==APP_KEY_MENU){
            uint32_t f=0;
            for(unsigned i=0;i<n;i++)f=10*f+(i<s->input_len?s->input_digits[i]:0);
            f=sp_clamp(f*100,s->radio.f_min,s->radio.f_max);
            s->input_len=0;
            if(sp_gap(s,f))f=f<37500000?35000000-sp_step():40000000;
            {
                s->view=s->previous_view;
                if(s->view==SP_VIEW_STILL)sp_set_freq(f);
                else{s->current_f=f;sp_reset(s);}
            }
        }
    }
    sp_text_changed();
}

void sp_aux_key_handle(spectrum_state_t *s,uint8_t key,bool held)
{
    if(s->view==SP_VIEW_INPUT){if(!held)input(s,key);return;}
    if(key==APP_KEY_INVALID && s->key_prev==APP_KEY_PTT){
        if(s->mr.armed)select_peak(s);
        else s->mr.armed=true;
    }else if(key==APP_KEY_EXIT){
        if(s->menu)s->menu=0;
        else{
            sp_toggle_rx(false);
            s->monitor=s->lock_agc=false;
            s->mr.profile=true;s->view=SP_VIEW_SPECTRUM;
        }
    }else if(key==APP_KEY_MENU && !held)s->menu=s->menu%3+1;
    else if(key==APP_KEY_SIDE1)s->monitor=!s->monitor;
    else if(key==APP_KEY_5 && !s->mr.active)sp_input_start(s);
    else if(key==APP_KEY_UP || key==APP_KEY_DOWN){
        int d=s->A->nav_dir(key);
        if(s->menu)gain_change(s,d);
        else{
            int step=s->settings.modulation==0?100:s->settings.modulation==1?50:10;
            uint32_t f=sp_clamp((int)s->measured_f+d*step,s->radio.f_min,s->radio.f_max);
            if(!sp_gap(s,f))sp_set_freq(f);
        }
    }
    sp_text_changed();
}

void sp_input_render(spectrum_state_t *s)
{
    char b[10],*p=b;
    for(unsigned i=0;i<s->input_dot+3u;i++){
        if(i==s->input_dot)*p++='.';
        *p++=i<s->input_len?'0'+s->input_digits[i]:'-';
    }
    *p=0;
    sp_memzero(s->A->fb[0]+36,70);
    s->A->print_normal(b,36,105,0);
}
