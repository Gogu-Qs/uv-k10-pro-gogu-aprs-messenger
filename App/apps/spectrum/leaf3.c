/* STILL leaf: tuned-frequency RSSI meter and gain menu. */
#include "spectrum_app.h"

static const uint8_t s_limit[] = { 121u, 115u, 109u, 103u, 97u, 91u, 85u, 79u, 73u, 63u };

void sp_still_tick(spectrum_state_t *s)
{
    sp_measure();
    s->peak.rssi = s->scan.rssi;
    s->rssi_smooth = s->rssi_smooth
        ? (uint16_t)((s->rssi_smooth * 3u + s->scan.rssi) >> 2) : s->scan.rssi;

    s->prevent_key = false;
    s->redraw = true;

    uint16_t level = s->settings.trigger;
    if (level <= SP_RSSI_INVALID - 4u) level += 4u;
    if (s->monitor || s->peak.rssi >= level) sp_toggle_rx(true);
}

static uint8_t isqrt16(uint16_t n)
{
    if (!n) return 0u;
    uint16_t x = n, y = (uint16_t)((x + 1u) >> 1);
    while (y < x) { x = y; y = (uint16_t)((x + n / x) >> 1); }
    return (uint8_t)x;
}

static uint8_t meter_x(spectrum_state_t *s, uint16_t rssi)
{
    const int32_t lo = s->settings.db_min * 2;
    const int32_t hi = s->settings.db_max * 2;
    const int32_t range = hi - lo;
    const int32_t db = sp_clamp(sp_rssi_dbm(rssi) * 2, lo, hi);
    if (range <= 0) return 0u;
    const uint8_t linear = (uint8_t)(((db - lo) * 121 + range / 2) / range);
    return (uint8_t)(((uint16_t)linear + isqrt16((uint16_t)linear * 121u)) / 2u);
}

static uint8_t reg_value(spectrum_state_t *s, uint8_t item)
{
    const uint16_t r = s->A->bk_read(0x13u);
    if (item == 1u) return (uint8_t)((r >> 8) & 3u);
    if (item == 2u) return (uint8_t)((r >> 5) & 7u);
    return (uint8_t)(r & 7u);
}

static void number(spectrum_state_t *s, int32_t value, uint8_t x, uint8_t y, bool invert)
{
    char b[12]; char *p = s->A->append_i32(b, value);
    *p++ = 'd'; *p++ = 'B'; *p = '\0';
    s->A->print_tiny(b, x, y, false, !invert);
}

static void draw_top(spectrum_state_t *s)
{
    char b[16]; char *p = s->A->append_u32(b, s->measured_f / 100000u);
    *p++ = '.';
    uint32_t rest = s->measured_f % 100000u;
    for (uint32_t div = 10000u; div; div /= 10u) {
        *p++ = (char)('0' + rest / div); rest %= div;
    }
    *p = '\0'; s->A->print_normal(b, 36u, 105u, 0u);
    sp_mode_labels(s, b);
}

static uint8_t s_value(int32_t dbm)
{
    const int32_t loss = -dbm;
    for (uint8_t i = 0u; i < sizeof(s_limit); i++)
        if (loss >= s_limit[i]) return i;
    return (uint8_t)sizeof(s_limit);
}

void sp_still_render(spectrum_state_t *s)
{
    s->A->display_clear();
    draw_top(s);
    const uint8_t pad = 3u;
    for (uint8_t i = 0; i < 121u; i++) s->A->fb[2][pad + i] = 0x10u;
    for (uint8_t i = 0; i < 121u; i += 5u) s->A->fb[2][pad + i] = 0x30u;
    for (uint8_t i = 0; i < 121u; i += 10u) s->A->fb[2][pad + i] = 0x70u;
    const uint8_t x = meter_x(s, s->rssi_smooth);
    for (uint8_t i = 0; i < x; i++) if (i % 5u) s->A->fb[2][pad + i] |= 7u;
    if (!s->monitor && sp_rssi_dbm(s->settings.trigger+4)<=s->settings.db_max) s->A->fb[2][pad + meter_x(s, s->settings.trigger+4)] = 0xFFu;

    const int32_t dbm = sp_rssi_dbm(s->rssi_smooth);
    char b[14]; char *p = b; *p++ = 'S'; *p++ = ':'; *p++ = ' ';
    p = s->A->append_u32(p, s_value(dbm)); *p = '\0';
    s->A->print_tiny(b, 4u, 25u, false, true);
    p = s->A->append_i32(b, dbm); *p++ = ' '; *p++ = 'd'; *p++ = 'B'; *p++ = 'm'; *p = '\0';
    s->A->print_tiny(b, 28u, 25u, false, true);
    for (uint8_t item = 1u; item <= 3u; item++) {
        const uint8_t x0 = (uint8_t)(4u + (item - 1u) * 30u);
        if (s->menu == item)
            for (uint8_t q = 0; q < 30u; q++) {
                s->A->fb[4][x0 + q] = 0xFFu; s->A->fb[5][x0 + q] = 0xFFu;
            }
        /* The item's name, then the gain each value of its field selects. */
        int8_t gain[GAIN_STRIDE];
        s->A->asset_read((uint16_t)(GAIN + (item - 1u) * GAIN_STRIDE), gain, GAIN_STRIDE);
        s->A->print_tiny((const char *)gain, (uint8_t)(x0 + 2u), 34u, false, s->menu != item);
        number(s, gain[GAIN_DB + reg_value(s, item)], (uint8_t)(x0 + 2u), 41u, s->menu == item);
    }
}
