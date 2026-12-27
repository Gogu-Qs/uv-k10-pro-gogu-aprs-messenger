/* TEXT leaf: infrequent labels rendered into three cached framebuffer pages. */
#include "spectrum_app.h"

static char *append_freq(spectrum_state_t *s, char *out, uint32_t f)
{
    char *p = s->A->append_u32(out, f / 100000u);
    *p++ = '.';
    uint32_t rest = f % 100000u;
    for (uint32_t div = 10000u; div; div /= 10u) {
        *p++ = (char)('0' + rest / div); rest %= div;
    }
    *p = '\0';
    return p;
}

static char *append_fixed2(spectrum_state_t *s, char *p, uint32_t v)
{
    p = s->A->append_u32(p, v / 100u); *p++ = '.';
    *p++ = (char)('0' + (v / 10u) % 10u); *p++ = (char)('0' + v % 10u);
    return p;
}

void sp_text_update(spectrum_state_t *s)
{
    const app_api_t *a=s->A;
    a->display_clear();
    char b[32],*p;
    append_freq(s,b,s->last_f);
    a->print_normal(b,36,105,0);
    sp_mode_labels(s,b);
    if(s->mr.active){
        char name[5];name[4]=0;
        const char *label=s->mr.list?"ALL":"OFF";
        if(s->mr.list && s->mr.list<=APP_MR_LISTS){
            if(a->mr(APP_MR_LIST_NAME,s->mr.list,name)<=0){
                name[0]='0';*a->append_u32(name+(s->mr.list<10),s->mr.list)=0;
            }
            label=name;
        }
        p=b;
        while(*label)*p++=*label++;
        *p++=' ';
        *a->append_u32(p,s->mr.count)=0;
        a->print_tiny(b,0,1,false,true);
        a->print_tiny("M:1",0,49,false,true);
        b[0]='M';b[1]=':';
        p=a->append_u32(b+2,s->mr.count);*p=0;
        a->print_tiny(b,128-4*(p-b),49,false,true);
        *a->append_u32(b+2,s->mr.channel+1)=0;
        a->print_tiny(b,52,49,false,true);
    }else{
        p=a->append_u32(b,sp_steps());*p++='x';*p=0;
        a->print_tiny(b,0,1,false,true);
        p=append_fixed2(s,b,sp_step()*s->range_stride);*p++='k';*p=0;
        a->print_tiny(b,0,7,false,true);
        append_freq(s,b,sp_start());a->print_tiny(b,0,49,false,true);
        p=append_freq(s,b,sp_end());a->print_tiny(b,128-4*(p-b),49,false,true);
        p=b;
        if(!s->radio.scan_start)*p++=0x7F;
        p=append_fixed2(s,p,s->radio.scan_start?sp_end()-sp_start():s->settings.move_step);
        *p++='k';*p=0;
        a->print_tiny(b,64-2*(p-b),49,false,true);
    }
    sp_memcpy(s->text_cache[0], s->A->fb[0], SP_WIDTH);
    sp_memcpy(s->text_cache[1], s->A->fb[1], SP_WIDTH);
    sp_memcpy(s->text_cache[2], s->A->fb[6], SP_WIDTH);
    s->text_dirty=false;
}

