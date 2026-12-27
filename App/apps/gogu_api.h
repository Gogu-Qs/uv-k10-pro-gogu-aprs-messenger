#pragma once
#include "app_api.h"
enum {
    APP_TEXT_START,
    APP_TEXT_SHORT,
    APP_TEXT_LONG,
    APP_TEXT_TICK_50MS,
};

enum {
    APP_CHAIN_NONE      = 0,
    APP_CHAIN_APRS_EDIT = 1,
    APP_CHAIN_APRS_TX   = 2,
    APP_CHAIN_FM_VFO    = 3,
    APP_CHAIN_FM_MEMORY = 4,
};
/* GOGUFW services deliberately live outside app_api_t.  APP_GoguApi() discovers
 * this table through asset_read's otherwise-invalid 0xffff offset, so future
 * official API levels remain free to append fields after byte 408. */
#define APP_GOGU_API_MAGIC 0x55474F47u /* "GOGU" little-endian */
#define APP_GOGU_API_MAJOR 1u
#define APP_GOGU_API_LEVEL 4u
#define APP_GOGU_API_QUERY 0xFFFFu

typedef struct gogu_api {
    uint32_t magic;
    uint8_t  major;
    uint8_t  level;
    uint16_t size;

    uint8_t (*launch_shortcut)(void);
    void (*print_small_y)(const char *text, uint8_t x, uint8_t y, bool inverted);
    void (*radio_service)(void);
    uint16_t (*search_default_channel)(void);
    bool (*search_channel_info)(uint16_t channel, char *name, uint8_t name_size);
    bool (*search_save)(uint32_t frequency, uint16_t tone,
                        uint8_t tone_type, bool single_frequency, uint16_t channel);

    /* Temporary private RF target.
     * Builds a non-persistent FM VFO at frequency (x10 Hz). The loader restores
     * the user's selected Full Watch/A/B target when the app returns. */
    void (*radio_tune)(uint32_t frequency);

    /* Legacy numeric deferred app-to-app chaining.
     * The request is acted on only after the current overlay has returned and
     * its staged configuration has been committed. */
    void (*chain_app)(uint8_t target);

    /* Private RF target with explicit output power.
     * Power is APP_RADIO_POWER_LOW1..HIGH. Like radio_tune(), the user's VFO
     * is restored automatically when the app returns. */
    void (*radio_tune_power)(uint32_t frequency, uint8_t power);

    /* Shared APRS profile radio target.
     * Tunes the private app VFO to APRS TX's persistent profile frequency and
     * output power, falling back to 144.800 MHz/HIGH if it is invalid. */
    void (*radio_tune_aprs)(void);

    /* GOGUFW Broadcast-FM extensions.
     * Name writes are staged in resident RAM and committed only after the
     * overlay returns, because the app executes from the flash cache buffer. */
    uint8_t (*fm_rssi_raw)(void);
    void (*fm_name_load)(uint8_t channel, char *name, uint8_t len);
    void (*fm_name_save)(uint8_t channel, const char *name, uint8_t len);
    void (*fm_names_erase)(void);
    void (*fm_live_rssi)(bool *enabled, bool write);
    void (*draw_header)(const char *title, const char *badge);
    void (*draw_dotted)(uint8_t y);
    void (*draw_footer)(const char *left, const char *center, const char *right);
    void (*draw_text_editor)(const char *title, const char *text, uint8_t max_len,
                             const char *primary_action, const char *mode,
                             bool multiline, const char *footer_center);

    /* Resident-channel priority while Broadcast FM runs.
     * Returns true while main-channel RX owns the audio/display, including the
     * same five-second post-RX hold used by the former resident FM screen.
     * Level 6: frequency zero runs this service without the FM chip. Pass
     * fm_scanning=true once to tune to the saved voice VFO, then poll every
     * 50 ms with false. Pause the app's audio capture before probing. */
    bool (*fm_radio_service)(uint16_t fm_freq, uint8_t fm_band, bool fm_scanning);

    /* API level 2: lets overlay editors use the resident text-editor caret
     * without changing the level-1 draw_text_editor signature. */
    void (*set_text_editor_cursor)(uint8_t cursor);
    /* Runs the same insertion editor as resident screens. The return value is
     * cursor in bits 0..7 and input mode in bits 8..15. */
    uint16_t (*text_editor)(char *text, uint8_t max_len, uint8_t key, uint8_t action);

    /* API level 3: normal analog voice PTT for split-frequency overlays. */
    bool (*voice_tx)(bool on);

    /* API level 4: resident F/key-lock state for modal overlays. Action 0
     * queries, 1 hides F, 2 toggles F and 3 toggles the persistent lock.
     * State-changing actions redraw the complete resident status bar. */
    uint8_t (*key_state)(uint8_t action);

    /* API level 5: non-persistent AM receive target at frequency (x10 Hz).
     * The selected resident VFO is restored when the overlay returns. */
    void (*radio_tune_am)(uint32_t frequency);

    /* API level 7: stage a 5 kHz receive frequency for the selected A/B VFO.
     * The firmware saves it and returns to the main screen on overlay exit. */
    bool (*stage_vfo_frequency)(uint32_t frequency);

} gogu_api_t;

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(gogu_api_t) == 112u,
               "GOGUFW extension ABI changed");
#endif

static inline const gogu_api_t *APP_GoguApi(const app_api_t *api)
{
    const gogu_api_t *gogu = NULL;
    /* APP_CAP_GOGU_EXT made the loader validate this provider before launch;
     * keep the app-side discovery tiny enough for the 4 KiB overlay. */
    if (api->asset_read(APP_GOGU_API_QUERY, &gogu, sizeof(gogu)) != sizeof(gogu))
        return NULL;
    return gogu;
}
