#include "spectrum_app.h"
/* ShowChannelName: looked up only while listening, and only for a frequency
 * other than the last one looked up (whose name is kept when RX closes). */
static void update_channel(spectrum_state_t *s)
{
    const uint32_t f = s->measured_f;
    if (s->mr.active || !s->listening || f == s->channel_f) return;
    s->channel_f = f; s->channel_name[0] = '\0';
    app_mr_channel_t ch;
    for (uint16_t i = 0; i < APP_MR_COUNT; i++) {
        if (s->A->mr(APP_MR_READ, i, &ch) >= 0 && ch.rx_frequency == f) {
            sp_memcpy(s->channel_name, ch.name, sizeof(s->channel_name));
            s->channel_name[sizeof(s->channel_name) - 1u] = '\0';
            return;
        }
    }
}

void sp_status(spectrum_state_t *s)
{
    update_channel(s);
    s->A->status_clear();
    char buf[28]; char *p = buf;
    *p++ = 'M';
    if (!s->scan.rssi) { *p++ = '-'; *p++ = '-'; }
    else p = s->A->append_i32(p, sp_rssi_dbm(s->scan.rssi));
    *p++ = '/';
    if (s->monitor || s->settings.trigger == SP_RSSI_INVALID) { *p++ = '-'; *p++ = '-'; }
    else p = s->A->append_i32(p, sp_rssi_dbm(s->settings.trigger));
    *p = '\0';
    s->A->print_tiny(buf, 0u, 1u, true, true);
    /* Same 17-column icon as the main screen. Remove the optional
       voltage or percentage before drawing a 10-character name. */
    s->A->battery_sample();
    s->A->draw_battery();
    sp_memzero(s->A->status_line+40,71);
    if ((s->mr.active || s->listening) && s->channel_name[0]) {
        uint8_t saved[70];
        sp_memcpy(saved, s->A->fb[0], sizeof(saved));
        sp_memzero(s->A->fb[0], sizeof(saved));
        s->A->print_normal(s->channel_name, 0u, 0u, 0u);
        /* Column 40 stays blank even if the font changes. */
        sp_memcpy(&s->A->status_line[41], s->A->fb[0]+1, sizeof(saved)-1);
        sp_memcpy(s->A->fb[0], saved, sizeof(saved));
    }
    s->A->blit_page(0u);
    s->redraw_status = false;
    s->status_timer = 0u;
}

