/* Paged Spectrum overlay: resident scan engine and leaf orchestrator. */
#include "spectrum_app.h"

#define REG_30 0x30u
#define REG_38 0x38u
#define REG_39 0x39u

static const uint16_t scan_steps[] = {
    1u, 10u, 50u, 100u, 250u, 500u, 625u, 833u, 1000u, 1250u,
    1500u, 2000u, 2500u, 5000u, 10000u,
};
spectrum_state_t *SP;

#define ROOT_NOINLINE __attribute__((noinline))

uint64_t __aeabi_idivmod(int32_t n, int32_t d) { return SP->A->idivmod(n, d); }
uint64_t __aeabi_idiv(int32_t n, int32_t d) __attribute__((alias("__aeabi_idivmod")));
uint64_t __aeabi_uidivmod(uint32_t n, uint32_t d) { return SP->A->uidivmod(n, d); }
uint64_t __aeabi_uidiv(uint32_t n, uint32_t d) __attribute__((alias("__aeabi_uidivmod")));

ROOT_NOINLINE void sp_memset(void *dst, uint8_t value, uint32_t len)
{
    uint8_t *d = (uint8_t *)dst;
    while (len--) *d++ = value;
}
ROOT_NOINLINE void sp_memcpy(void *dst, const void *src, uint32_t len)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (len--) *d++ = *s++;
}
ROOT_NOINLINE int32_t sp_clamp(int32_t value, int32_t lo, int32_t hi)
{
    return value < lo ? lo : value > hi ? hi : value;
}

ROOT_NOINLINE uint16_t sp_step(void) { return scan_steps[SP->settings.step_index]; }
bool sp_center_mode(void) { return !SP->radio.scan_start && SP->settings.step_index<4; }
uint16_t sp_steps(void) { return SP->scan.count; }
uint32_t sp_offset(uint32_t i) { i*=SP->range_stride; return sp_step()==833 ? i*2500u/3u : i*sp_step(); }
uint32_t sp_start(void) { return SP->window; }
uint32_t sp_end(void) { return SP->radio.scan_start ? SP->radio.scan_stop : SP->window+sp_offset(sp_steps()-1); }
ROOT_NOINLINE int32_t sp_rssi_dbm(uint16_t rssi)
{
    return (int32_t)(rssi / 2u) - 160 + SP->radio.dbm_corr;
}

/* FREQUENCY_RoundToStep(f, 833), the only step the resident analyser rounds
 * to: the three aviation 8.33 kHz channels of each 25 kHz block, as typed. */
ROOT_NOINLINE void sp_set_freq(uint32_t f)
{

    SP->measured_f = f;
    SP->A->bk_write(REG_38, (uint16_t)f);
    SP->A->bk_write(REG_39, (uint16_t)(f >> 16));
    (void)SP->A->radio_ctl(APP_RADIO_RX_PATH, f, NULL);
    const uint16_t reg30 = SP->A->bk_read(REG_30);
    SP->A->bk_write(REG_30, 0u);
    SP->A->bk_write(REG_30, reg30);
}

ROOT_NOINLINE void sp_toggle_rx(bool on)
{
    if (SP->listening == on) return;
    SP->listening = on;
    uint32_t mode = ((uint32_t)SP->settings.step_index << APP_RADIO_SPECTRUM_STEP_SHIFT) |
                    ((uint32_t)SP->settings.listen_bw << APP_RADIO_SPECTRUM_BW_SHIFT);
    if (on) mode |= APP_RADIO_SPECTRUM_ON;
    if (SP->lock_agc) mode |= APP_RADIO_SPECTRUM_AGC_DISABLE;
    (void)SP->A->radio_ctl(APP_RADIO_SPECTRUM_RX, mode, NULL);
    if (on) {
        SP->listen_low = 0u;
        SP->listen_prev = SP->peak.rssi;
        SP->listen_timer = 32u;
        SP->skip = SP->drops = SP->deep = SP->check = 0;
        SP->delta = 0;
    } else {
        SP->listen_low = 0u;
        SP->listen_prev = SP_RSSI_INVALID;
    }
    sp_text_changed();
}

ROOT_NOINLINE void sp_text_changed(void)
{
    SP->text_dirty = true;
    SP->redraw = true;
    SP->redraw_status = true;
}

ROOT_NOINLINE bool sp_leaf(uint8_t id)
{
    if (SP->loaded_leaf == id) return true;
    if (SP->A->leaf_load(id)) {
        SP->loaded_leaf = id;
        return true;
    }
    SP->loaded_leaf = 0xFFu;
    SP->running = false;
    return false;
}

/* i < count, so a large range's slot is always below SP_WIDTH. */
static uint8_t history_slot(uint16_t i)
{
    if (SP->scan.count > SP_WIDTH)
        return (uint8_t)((uint32_t)i * SP_WIDTH / SP->scan.count);
    return (uint8_t)i;
}

static void history_set(uint16_t i, uint16_t rssi)
{
    if(i>=SP->scan.count)return;
    const uint8_t slot = history_slot(i);
    if (rssi == SP_RSSI_INVALID) { SP->rssi_history[slot] = rssi; return; }
    const uint16_t prev = SP->rssi_history[slot];
    if (SP->scan.count > SP_WIDTH && prev == SP_RSSI_INVALID) return;
    if (rssi >= prev) SP->rssi_history[slot] = rssi;
    else if (SP->scan.count > SP_WIDTH)
        SP->rssi_history[slot] = (uint16_t)((3u * prev + rssi) >> 2);
    else
        SP->rssi_history[slot] = (uint16_t)((prev + rssi) >> 1);
}

ROOT_NOINLINE void sp_measure(void)
{
    uint16_t rssi = 0u;
    (void)SP->A->radio_ctl(APP_RADIO_RSSI_SAMPLE, 0u, &rssi);
    SP->scan.rssi = rssi & 0x01FFu;
    if(SP->view==SP_VIEW_SPECTRUM) history_set(SP->scan.i, SP->scan.rssi);
}

static void reset_sweep(void)
{
    sp_toggle_rx(false);
    if (sp_leaf(SP_LEAF_GEOMETRY)) sp_geometry(SP);
}

static void render(void)
{
    const uint8_t view = SP->view;
    if (SP->redraw_status && sp_leaf(SP_LEAF_STATUS)) sp_status(SP);
    if (view == SP_VIEW_INPUT) {
        if (sp_leaf(SP_LEAF_INPUT)) sp_input_render(SP);
    } else if (view == SP_VIEW_SPECTRUM) {
        if (SP->text_dirty && sp_leaf(SP_LEAF_TEXT)) sp_text_update(SP);
        if (sp_leaf(SP_LEAF_CURVE)) sp_curve_render(SP);
    } else if (sp_leaf(SP_LEAF_STILL)) sp_still_render(SP);
    SP->A->viewer_update();
    SP->redraw = false;
}

static void handle_key(uint8_t key, bool held)
{
    if (key==APP_KEY_K10_VM && SP->view==SP_VIEW_SPECTRUM) key=APP_KEY_MENU;
    if (held && key!=APP_KEY_UP && key!=APP_KEY_DOWN && key!=APP_KEY_MENU &&
        key!=APP_KEY_3 && key!=APP_KEY_9 && key!=APP_KEY_STAR && key!=APP_KEY_F) return;
    if (SP->view==SP_VIEW_INPUT) {
        if(sp_leaf(SP_LEAF_INPUT)) sp_aux_key_handle(SP,key,held);
    } else if (key==APP_KEY_SIDE2 || key==APP_KEY_3 || key==APP_KEY_9 ||
               key==APP_KEY_STAR || key==APP_KEY_F || key==APP_KEY_6 || key==APP_KEY_0) {
        if (sp_leaf(SP_LEAF_KEYS)) sp_key_handle(SP,key,held);
    } else if (SP->view==SP_VIEW_STILL) {
        if (sp_leaf(SP_LEAF_INPUT)) sp_aux_key_handle(SP,key,held);
    } else if ((key==APP_KEY_MENU && !held) || (key==APP_KEY_4 && SP->mr.active)) {
        if (!SP->radio.scan_start && sp_leaf(SP_LEAF_LISTS)) sp_memory_key(SP,key,held);
    } else if (sp_leaf(SP_LEAF_KEYS)) sp_key_handle(SP,key,held);
}

static void input_tick(void)
{
    const uint8_t key = SP->A->get_key();
    const uint8_t prev = SP->key_prev;

    /* MENU in the spectrum view: short press acts on release, long press once
     * at count 16. Leaving MENU for any other key forgets the press. */
    if (prev == APP_KEY_MENU && key != APP_KEY_MENU) {
        if (key == APP_KEY_INVALID && SP->view == SP_VIEW_SPECTRUM &&
            SP->menu_short && !SP->menu_long)
            handle_key(APP_KEY_MENU, false);
        SP->menu_short = false; SP->menu_long = false;
    }
    /* SIDE2 on release: get_key turns the backlight full on while a key is held. */
    if (key == APP_KEY_INVALID && prev == APP_KEY_PTT && SP->view == SP_VIEW_STILL)
        handle_key(APP_KEY_INVALID,false);
    if (key == APP_KEY_INVALID && prev == APP_KEY_SIDE2)
        handle_key(APP_KEY_SIDE2, false);
    if (key != APP_KEY_INVALID && key == prev) {
        if (SP->key_count < 16u) SP->key_count++;
        else SP->key_count = (uint8_t)(SP->key_count - 3u);
        SP->A->delay_ms(20u);
    } else SP->key_count = 0u;

    if (SP->key_count == 3u || SP->key_count == 16u) {
        if (SP->view == SP_VIEW_SPECTRUM && key == APP_KEY_MENU) {
            if (SP->key_count == 3u) { SP->menu_short = true; SP->menu_long = false; }
            else if (!SP->menu_long) {
                SP->menu_short = false; SP->menu_long = true;
                handle_key(key, true);
            }
        } else if (key != APP_KEY_SIDE2)
            handle_key(key, SP->key_count == 16u);
    }
    SP->key_prev = key;
}

static void tick(void)
{
    input_tick();
    if (!SP->running) return;
    if (SP->view!=SP_VIEW_INPUT) {
        if(SP->rearm_scan && SP->view==SP_VIEW_SPECTRUM) reset_sweep();
        if(SP->listening) {
            if(SP->listen_timer){SP->listen_timer--;SP->A->delay_ms(1);}
            else if(sp_leaf(SP_LEAF_RUNTIME)) sp_runtime_listen(SP);
        } else if (SP->view==SP_VIEW_STILL) {
            if(sp_leaf(SP_LEAF_STILL)) sp_still_tick(SP);
        } else if(sp_leaf(SP_LEAF_MEMORY) && sp_sample_tick(SP) && sp_leaf(SP_LEAF_PEAKS))
            sp_decide(SP);
    }
    if (++SP->status_timer > 4096u) SP->redraw_status = true;
    if (SP->redraw || ++SP->render_timer >= 20u) {
        render(); SP->render_timer = 0u;
    }
    SP->A->blit_page((uint8_t)(SP->render_page + 1u));
    if (++SP->render_page >= 7u) SP->render_page = 0u;
    SP->A->backlight_update();
    if (SP->light) SP->A->radio_ctl(APP_RADIO_BRIGHTNESS,SP->light==1,NULL);
}

/* SP is an app-wide convenience pointer, but its target deliberately remains
 * app_main's stack object: app_main does not return until the app has stopped,
 * and no callback or leaf can run afterwards. GCC cannot prove that lifetime.
 * The loader refuses this app below API level 5 (APP_API_MIN in build.sh), so
 * leaf_load and radio_ctl are both there. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdangling-pointer"
__attribute__((section(".text.entry"), used))
void app_main(const app_api_t *api)
{
    spectrum_state_t state;
    sp_memzero(&state, sizeof(state));
    SP = &state; state.A = api; state.loaded_leaf = 0xFFu;
    if (!sp_leaf(SP_LEAF_LIFE) || !sp_life(&state, true)) return;

    if(state.start_mr && sp_leaf(SP_LEAF_LISTS)) sp_memory_key(SP,APP_KEY_MENU,false);
    while (state.running) tick();

    sp_toggle_rx(false);
    sp_set_freq(state.initial_f);
    if (sp_leaf(SP_LEAF_LIFE)) (void)sp_life(&state, false);
    api->backlight_on();
}
#pragma GCC diagnostic pop
