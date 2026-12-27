static TEXT_INPUT_Editor_t app_text_editor;

static void app_set_text_editor_cursor(uint8_t cursor)
{
    UI_GOGU_TextEditorCursor = cursor;
}

static uint16_t app_text_editor_service(char *text, uint8_t max_len, uint8_t key, uint8_t action)
{
    if (action == APP_TEXT_START)
        TEXT_INPUT_Start(&app_text_editor, text, max_len);
    else if (action == APP_TEXT_SHORT)
        TEXT_INPUT_HandleKey(&app_text_editor, (KEY_Code_t)key);
    else if (action == APP_TEXT_LONG)
        TEXT_INPUT_HandleLongKey(&app_text_editor, (KEY_Code_t)key);
    else if (action == APP_TEXT_TICK_50MS)
        for (uint8_t i = 0u; i < 5u; i++) TEXT_INPUT_Tick(&app_text_editor);
    return (uint16_t)(TEXT_INPUT_GetDisplayCursor(&app_text_editor) |
                      ((uint16_t)app_text_editor.mode << 8));
}
enum { APP_KEY_STATE_QUERY, APP_KEY_STATE_F_OFF, APP_KEY_STATE_F_TOGGLE,
       APP_KEY_STATE_LOCK_TOGGLE };
static uint8_t app_key_state(uint8_t action)
{
    if (action == APP_KEY_STATE_LOCK_TOGGLE) {
        gWasFKeyPressed = false;
        COMMON_KeypadLockToggle();
    } else if (action == APP_KEY_STATE_F_OFF) {
        gWasFKeyPressed = false;
    } else if (action == APP_KEY_STATE_F_TOGGLE && !gEeprom.KEY_LOCK) {
        gWasFKeyPressed = !gWasFKeyPressed;
    } else {
        return (gEeprom.KEY_LOCK ? 1u : 0u) | (gWasFKeyPressed ? 2u : 0u);
    }

    UI_DisplayStatus();
    ST7565_BlitStatusLine();
    return (gEeprom.KEY_LOCK ? 1u : 0u) | (gWasFKeyPressed ? 2u : 0u);
}
#define APP_FM_NAMES_ADDR 0x000D1000u
#define APP_FM_NAMES_MAGIC 0x4747464Du
#define APP_FM_NAME_LEN 16u

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t count;
    uint8_t reserved[10];
} app_fm_names_store_t;

static bool app_fm_names_valid(void)
{
    app_fm_names_store_t h;
    PY25Q16_ReadBuffer(APP_FM_NAMES_ADDR, &h, sizeof(h));
    return h.magic == APP_FM_NAMES_MAGIC && h.version == 1u &&
           h.count == APP_FM_CH_MAX;
}

static uint8_t app_fm_rssi_raw(void)
{
    return (uint8_t)BK1080_REG_10_GET_RSSI(BK1080_ReadRegister(BK1080_REG_10));
}

static void app_fm_name_load(uint8_t channel, char *name, uint8_t len)
{
    if (name == NULL || len == 0u)
        return;
    name[0] = '\0';
    if (channel >= APP_FM_CH_MAX)
        return;

    const uint8_t n = len < APP_FM_NAME_LEN ? len : APP_FM_NAME_LEN;
    if (app_state.fm_name_pending && app_state.fm_name_channel == channel) {
        memcpy(name, app_state.fm_name, n);
    } else if (!app_state.fm_names_erase && app_fm_names_valid()) {
        PY25Q16_ReadBuffer(APP_FM_NAMES_ADDR + sizeof(app_fm_names_store_t) +
                           (uint32_t)channel * APP_FM_NAME_LEN, name, n);
        if ((uint8_t)name[0] == 0xFFu)
            name[0] = '\0';
    }
    name[n - 1u] = '\0';
}

static void app_fm_name_save(uint8_t channel, const char *name, uint8_t len)
{
    if (channel >= APP_FM_CH_MAX || name == NULL)
        return;
    memset(app_state.fm_name, 0, APP_FM_NAME_LEN);
    if (len >= APP_FM_NAME_LEN)
        len = APP_FM_NAME_LEN - 1u;
    memcpy(app_state.fm_name, name, len);
    app_state.fm_name_channel = channel;
    app_state.fm_name_pending = true;
}

static void app_fm_names_erase(void)
{
    app_state.fm_names_erase = true;
    app_state.fm_name_pending = false;
}

static void app_fm_names_commit(void)
{
    if (!app_state.fm_names_erase && !app_state.fm_name_pending)
        return;

    if (app_state.fm_names_erase || !app_fm_names_valid()) {
        const app_fm_names_store_t h = {
            APP_FM_NAMES_MAGIC, 1u, APP_FM_CH_MAX, {0}
        };
        PY25Q16_SectorErase(APP_FM_NAMES_ADDR);
        PY25Q16_WriteBuffer(APP_FM_NAMES_ADDR, &h, sizeof(h), false);
    }
    if (app_state.fm_name_pending)
        PY25Q16_WriteBuffer(APP_FM_NAMES_ADDR + sizeof(app_fm_names_store_t) +
                           (uint32_t)app_state.fm_name_channel * APP_FM_NAME_LEN,
                           app_state.fm_name, APP_FM_NAME_LEN, false);
    app_state.fm_names_erase = false;
    app_state.fm_name_pending = false;
}
static void app_fm_live_rssi(bool *enabled, bool write)
{
    static bool live_rssi;
    if (enabled == NULL)
        return;
    if (write) {
        live_rssi = *enabled;
        app_state.fm_dirty = true;
    } else {
        *enabled = live_rssi;
    }
}

#include "ui/main.h"
static bool fm_priority(uint16_t f,uint8_t b,bool scanning)
{
    bool listen = !scanning && !app_state.fm_guard;
    APP_ModalRadioService(listen);
    if (!listen) {
        if (app_state.fm_guard && --app_state.fm_guard<26 && !g_SquelchLost)
            app_state.fm_guard = 0;
        return false;
    }
    if (FUNCTION_IsRx()) {
        if (!app_state.fm_hold) {
            BK1080_Init0();
            BK4819_PickRXFilterPathBasedOnFrequency(gRxVfo->pRX->Frequency);
            gUpdateDisplay = true;
        }
        app_state.fm_hold=100;
    } else if (!app_state.fm_hold) return false;
    else if (!--app_state.fm_hold) {
        app_fm_enter(f,b);
        return false;
    }
    if (gUpdateDisplay) { UI_DisplayMain(); gUpdateDisplay=false; }
    return true;
}
static void fm_chain(uint8_t target) {
    app_handoff(target==APP_CHAIN_FM_MEMORY?"FM Memory":"FM VFO",NULL,0);
}
static uint8_t launch_mode(void){return search_mode;}
static const gogu_api_t gogu_api = {
    .magic=APP_GOGU_API_MAGIC,.major=1,.level=APP_GOGU_API_LEVEL,.size=sizeof(gogu_api_t),
    .launch_shortcut=launch_mode,.print_small_y=UI_GOGU_PrintSmallAtY,
    .chain_app=fm_chain,
    .search_default_channel=SCANNER_OverlayDefaultChannel,
    .search_channel_info=SCANNER_OverlayChannelInfo, .search_save=SCANNER_OverlaySave,
    .fm_rssi_raw=app_fm_rssi_raw, .fm_name_load=app_fm_name_load,
    .fm_name_save=app_fm_name_save, .fm_names_erase=app_fm_names_erase,
    .fm_live_rssi=app_fm_live_rssi, .draw_header=UI_GOGU_DrawHeader,
    .draw_dotted=UI_GOGU_DrawDottedSeparator, .draw_footer=UI_GOGU_DrawFooter,
    .draw_text_editor=UI_GOGU_DrawTextEditor, 
    .set_text_editor_cursor=app_set_text_editor_cursor,
    .text_editor=app_text_editor_service,

    .fm_radio_service=fm_priority,.key_state=app_key_state
};
