/* SPDX-License-Identifier: Apache-2.0 */
#include "app/aprs/aprs_service.h"
#include "app/aprs/aprs_ui.h"
#include "app/aprs.h"
#include "app/aprs/aprs_watch.h"
#include "app/app.h"
#include "app/gps.h"
#include "app/dtmf.h"
#include "app/action.h"
#include "ui/inputbox.h"
#include "app/scanner.h"
#include "app/chFrScanner.h"
#include "audio.h"
#include "driver/bk4819.h"
#include "driver/gpio.h"
#include "driver/keyboard.h"
#include "driver/backlight.h"
#include "driver/system.h"
#include "functions.h"
#include "frequencies.h"
#include "radio.h"
#include "misc.h"
#include "helper/battery.h"
#include "scheduler.h"
#include "settings.h"
#include "ui/ui.h"
#include "ui/helper.h"
#include "fw_assets.h"
#include "py32f0xx.h"
#include "external/printf/printf.h"
#include <string.h>

static APRS_Watch watch;
static VFO_Info_t aprs_vfo;
static bool capture, unread, beep_pending, init, tx_pending, beacon_pending;
bool gAprsOverlayActive;
static uint8_t led_state;
static uint32_t battery_due;
static uint8_t retries;
static uint32_t led_start;
static uint32_t voice_until, tx_due, tx_timeout, ack_due, ack_expires, beacon_expires, beep_due, notice_until;
static char ack_peer[10],ack_id[6],tx_peer[10],tx_id[6];
static char tx_text[68];
enum {ST_IDLE,ST_TX_LOCK,ST_BATTERY,ST_BUSY,ST_PENDING,ST_APRS_OFF,ST_SET_PROFILE,ST_INVALID,ST_STORE_ERR,ST_SET_POSITION,ST_REJ,ST_ABORT,ST_NO_ACK,ST_NO_FIX,ST_GPS_OFF,ST_GPS_ON,ST_PREVIEW};
static const char states[][13] FW_ASSET={"","TX LOCK","BATTERY","BUSY","PENDING","APRS OFF","SET PROFILE","INVALID","STORE ERR","SET POSITION","REJ","ABORT","NO ACK","NO GPS FIX","GPS OFF","GPS ON"};
static uint8_t state,failure_reason;
static bool failure_beep, preview_light, ps_window;

static bool preview_idle(void);
static uint32_t now_ms(void){return SCHEDULER_GetTick10ms()*10u;}
static bool due(uint32_t now,uint32_t target){return (int32_t)(now-target)>=0;}
static void init_once(void)
{
    if(init)return;
    init=true;APRS_StoreInit();unread=APRS_StoreUnread();
    voice_until=now_ms()+140u;
}
bool APRS_ServiceEnabled(void){init_once();return gAprsSettings.enabled;}
bool APRS_ServiceOwnsRadio(void){return watch.active||capture;}
bool APRS_ServiceUnread(void){return unread;}
static void send_notice(bool success)
{
    APRS_ServiceCancelPreview();
    failure_reason=success?0:state;
    failure_beep=!success;
    notice_until=now_ms()+2000u;gUpdateDisplay=true;
}
void APRS_ServiceGpsNotice(bool enabled)
{
    APRS_ServiceCancelPreview();
    failure_reason=enabled?ST_GPS_ON:ST_GPS_OFF;
    notice_until=now_ms()+2000u;
    gUpdateStatus=true;
}
void APRS_ServiceDrawSendNotice(bool main_screen)
{
    if(notice_until&&gCurrentFunction==FUNCTION_FOREGROUND){
        if(failure_reason==ST_PREVIEW){if(main_screen&&preview_idle())APRS_UI_DrawPreview();else APRS_ServiceCancelPreview();return;}
        char b[13];FW_ASSETS_STRCPY(b,states,failure_reason);
        if(failure_reason>=ST_NO_FIX) UI_GOGU_DrawFloatingPopup(b,NULL);
        else UI_GOGU_DrawFloatingPopup(failure_reason?"TX FAILED":"APRS SENT",failure_reason?b:NULL);
    }
}

void APRS_ServiceCancelPreview(void)
{
    if(notice_until&&failure_reason==ST_PREVIEW){
        if(preview_light){
            preview_light=false;
            if(!BACKLIGHT_IsOn())BACKLIGHT_SetBrightness(gEeprom.BACKLIGHT_MIN);
        }
        notice_until=0;gUpdateDisplay=true;gUpdateStatus=true;
    }
}

/* K10 uses the existing TIM14 sampler, battery arbitration and Bell 202 decoder. */
static void adc_start(void){APRS_RxStart();capture=gAprsRxActive;}
static void adc_stop(void){if(capture)APRS_RxStop();capture=false;}

static bool frequency_valid(void){return gAprsSettings.frequency_khz>=18000u&&gAprsSettings.frequency_khz<=1300000u&&RX_freq_check(gAprsSettings.frequency_khz*100u)==0;}
static bool eligible(void)
{
    return !gAprsOverlayActive&&gAprsSettings.enabled&&frequency_valid()&&(gCurrentFunction==FUNCTION_FOREGROUND||(gCurrentFunction==FUNCTION_POWER_SAVE&&!gRxIdleMode))&&
        !gReducedService&&gBatteryDisplayLevel!=0&&!gFlagPrepareTX&&!gMonitor&&!gPttIsPressed&&!GPIO_IsPttPressed()&&!g_SquelchLost&&
        !SerialConfigInProgress()&&!gCssBackgroundScan&&gScanStateDir==SCAN_OFF&&!SCANNER_IsScanning()
#ifdef ENABLE_FEAT_F4HWN_SLEEP
        && !APP_IsScreenSaverDisplayed()
#endif
        ;
}
static bool preview_idle(void)
{
    return gCurrentFunction==FUNCTION_FOREGROUND&&gScreenToDisplay==DISPLAY_MAIN&&
        (gRequestDisplayScreen==DISPLAY_INVALID||gRequestDisplayScreen==DISPLAY_MAIN)&&
        !gInputBoxIndex&&!gDTMF_InputMode&&!gEeprom.KEY_LOCK&&!gKeypadLocked&&!gWasFKeyPressed&&
        gKeyReading0==KEY_INVALID&&gKeyReading1==KEY_INVALID&&!gRxVfoIsActive&&
#ifdef ENABLE_FEAT_F4HWN_ACTION_PICKER
        !gActionPickerKey&&
#endif
        !APP_IsScreenSaverDisplayed()&&eligible();
}
static bool carrier(void){return (BK4819_ReadRegister(BK4819_REG_0C)&2u)!=0;}
void APRS_ServiceTuneOverlay(void)
{
    if (!frequency_valid()) return;
    uint32_t freq = gAprsSettings.frequency_khz * 100u;
    RADIO_InitInfo(&aprs_vfo, FREQ_CHANNEL_FIRST + FREQUENCY_GetBand(freq), freq);
    aprs_vfo.Modulation = MODULATION_FM;
    aprs_vfo.CHANNEL_BANDWIDTH = BK4819_FILTER_BW_WIDE;
    aprs_vfo.OUTPUT_POWER = OUTPUT_POWER_LOW1 + gAprsPower;
    aprs_vfo.TX_LOCK = true;
    RADIO_ConfigureSquelchAndOutputPower(&aprs_vfo);
    gRxVfo = gTxVfo = gCurrentVfo = &aprs_vfo;
}
static void tune(void)
{
    VFO_Info_t *rx=gRxVfo,*tx=gTxVfo,*current=gCurrentVfo;
    APRS_ServiceTuneOverlay();
    RADIO_SetupRegisters(false);
    BK4819_SetAF(BK4819_AF_FM);
    /* FM discriminator feeds PA4, not the speaker. No public RX state. */
    AUDIO_AudioPathOff();gEnableSpeaker=false;
    gRxVfo=rx;gTxVfo=tx;gCurrentVfo=current;
    gScheduleDualWatch=false;gDualWatchActive=false;led_state=0;
}
void APRS_ServiceRelease(void)
{
    if(!watch.active&&!capture)return;
    adc_stop();watch.active=false;led_state=0;
    RADIO_SetupRegisters(false);
    /* A complete voice dwell on each VFO before borrowing the tuner again. */
    voice_until=now_ms()+180u;
    if(gEeprom.DUAL_WATCH!=DUAL_WATCH_OFF){
        gScheduleDualWatch=false;
        gDualWatchCountdown_10ms=dual_watch_count_toggle_10ms;
        voice_until+=100u;
    }
}
/* Overlay apps run synchronously with the APRS sample IRQ stopped.
 * Only the disposable decoder work area is borrowed by their deeper stack.
 * Initialize before launch so a status callback cannot initialize it mid-app. */
void APRS_ServiceOverlayBegin(void)
{
    init_once();APRS_ServiceCancelPreview();APRS_ServiceRelease();gAprsOverlayActive=true;
}
void APRS_ServiceOverlayEnd(void)
{
    gAprsOverlayActive=false;
    voice_until=now_ms()+280u;
}
static uint32_t cycles(void)
{
    uint32_t t,v;do{t=SCHEDULER_GetTick10ms();v=SysTick->VAL;}while(t!=SCHEDULER_GetTick10ms());
    if(SCB->ICSR&SCB_ICSR_PENDSTSET_Msk){v=SysTick->VAL;t++;}
    return t*(SysTick->LOAD+1u)+(SysTick->LOAD-v);
}
typedef struct {uint32_t deadline;uint8_t ones;bool mark;} BitTx;
static bool tx_bit(BitTx *b,bool bit){
    if(GPIO_IsPttPressed())return false;
    if(!bit){b->mark=!b->mark;BK4819_WriteRegister(BK4819_REG_71,b->mark?12389u:22714u);}
    b->deadline+=SystemCoreClock/1200u;
    while((int32_t)(cycles()-b->deadline)<0){if(GPIO_IsPttPressed())return false;}return true;
}
static bool tx_byte(BitTx *b,uint8_t value,bool stuff){
    for(uint8_t i=0;i<8;i++){bool bit=value&1u;value>>=1;if(!tx_bit(b,bit))return false;
        if(stuff){if(!bit)b->ones=0;else if(++b->ones==5){if(!tx_bit(b,false))return false;b->ones=0;}}
    }return true;
}
static bool tx_permitted(void)
{
    if(!gAprsSettings.enabled)state=ST_APRS_OFF;
    else if(!frequency_valid()||(gEeprom.KEY_LOCK&&(gSetting_set_lck&SET_LCK_PTT))||TX_freq_check(gAprsSettings.frequency_khz*100u)!=0)state=ST_TX_LOCK;
    else if(!gBatteryDisplayLevel||gBatteryDisplayLevel>6)state=ST_BATTERY;
    else return true;
    return false;
}
/* Return 0 busy/deferred, 1 sent, -1 blocked/aborted. */
static int send_frame(const APRS_Frame *f)
{
    if(!eligible())return 0;
    if(!tx_permitted())return -1;
    BATTERY_Sample(false);
    if(gBatteryDisplayLevel==0||gBatteryDisplayLevel>6){state=ST_BATTERY;return -1;}
    tune();SYSTEM_DelayMs(25);
    if(carrier()||GPIO_IsPttPressed()){RADIO_SetupRegisters(false);state=ST_BUSY;return 0;}
    VFO_Info_t *rx=gRxVfo,*tx=gTxVfo,*current=gCurrentVfo;
    gRxVfo=gTxVfo=gCurrentVfo=&aprs_vfo;
    RADIO_SetTxParameters();BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED,true);BK4819_DisableScramble();
    BK4819_WriteRegister(BK4819_REG_51,0);
    /* Non-loopback Bell 202 transmit: GPIO speaker path stays disabled. */
    AUDIO_AudioPathOff();gEnableSpeaker=false;
    BK4819_TransmitTone(false,1200);
    BitTx b={.deadline=cycles(),.mark=true};bool ok=true;
    for(unsigned i=0;i<45&&ok;i++)ok=tx_byte(&b,0x7e,false);
    for(unsigned i=0;i<f->length&&ok;i++)ok=tx_byte(&b,f->bytes[i],true);
    for(unsigned i=0;i<3&&ok;i++)ok=tx_byte(&b,0x7e,false);
    BK4819_EnterTxMute();BK4819_WriteRegister(BK4819_REG_70,0);
    BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);
    gRxVfo=rx;gTxVfo=tx;gCurrentVfo=current;RADIO_SetupRegisters(false);
    voice_until=now_ms()+140u;if(!ok)state=ST_ABORT;
    return ok?1:-1;
}
static void set_tx_status(uint8_t status)
{
    APRS_Message m;
    for(uint8_t i=0;i<APRS_StoreCount(APRS_SENT);i++)
        if(APRS_StoreGet(APRS_SENT,i,&m)&&!strcmp(m.peer,tx_peer)&&!strcmp(m.id,tx_id)){
            m.status=status;APRS_StorePut(APRS_SENT,i,&m);break;
        }
    tx_pending=false;gUpdateDisplay=true;
    if(status==APRS_FAILED)send_notice(false);
}
bool APRS_ServiceSend(const char *to,const char *text)
{
    init_once();char from[10],normalized[10];
    if(tx_pending){state=ST_PENDING;goto fail;}
    if(!tx_permitted())goto fail;
    if(!APRS_SettingsAddress(&gAprsSettings,from)||
       !APRS_NormalizeAddress(to,normalized)){state=ST_SET_PROFILE;goto fail;}
    APRS_Message m={0};if(gAprsSettings.ack)snprintf(m.id,sizeof(m.id),"%u",(unsigned)APRS_StoreNextId());
    APRS_Frame f;
    if(!APRS_BuildSms(&f,from,gAprsSettings.path,normalized,text,m.id[0]?m.id:NULL)){state=ST_INVALID;goto fail;}
    strcpy(m.peer,normalized);strcpy(m.text,text);m.status=APRS_PENDING;
    if(!APRS_StoreAdd(APRS_SENT,&m)){state=ST_STORE_ERR;goto fail;}
    strcpy(tx_peer,m.peer);strcpy(tx_id,m.id);strcpy(tx_text,m.text);
    tx_pending=true;retries=0;tx_due=now_ms();tx_timeout=tx_due+90000u;return true;
fail:send_notice(false);return false;
}
#include "aprs_beacon.inc"
#include "aprs_receive.inc"
static void notification(bool receiving)
{
    if(!watch.active&&beep_pending&&due(now_ms(),beep_due)){beep_pending=false;AUDIO_PlayBeep(BEEP_MESSAGE_ALERT_FORCE);gBeepToPlay=BEEP_NONE;voice_until=now_ms()+140u;}
    uint8_t lights=receiving;
    if(!receiving&&gAprsSettings.led&&unread){
        uint32_t t=now_ms();if(!led_start||t-led_start>=3000u)led_start=t;uint32_t phase=t-led_start;
        /* The K10 red LED follows PA activity. Never key TX or toggle GPS
         * to emulate yellow. Use a longer green pulse for profile 2. */
        lights = gAprsSettings.led == 2 ? phase < 300u :
                 phase < 80u || (phase >= 220u && phase < 300u);
    }else if(!receiving)led_start=0;
    if(lights!=led_state){
        BK4819_ToggleGpioOut(BK4819_GPIO6_PIN2_GREEN,lights&1);
        led_state=lights;
    }
}
void APRS_ServiceTick(void)
{
    init_once();uint32_t now=now_ms();
    if(notice_until&&due(now,notice_until)){APRS_ServiceCancelPreview();notice_until=0;gUpdateDisplay=true;}
    if(beacon_pending&&due(now,beacon_expires)){beacon_pending=false;state=ST_BUSY;send_notice(false);}
    bool allowed=eligible();
    auto_beacon(now,allowed && !watch.active && !tx_pending && !ack_expires);
    if(notice_until&&failure_reason==ST_PREVIEW){
        if(!preview_idle())APRS_ServiceCancelPreview();
        else if(preview_light&&BACKLIGHT_GetBrightness()!=gEeprom.BACKLIGHT_MAX)BACKLIGHT_SetBrightness(gEeprom.BACKLIGHT_MAX);
    }
    if(watch.active){
        if(!allowed){APRS_ServiceRelease();return;}
        APRS_Frame f;
        if(APRS_K10Frame(&f)){
            int16_t rssi=BK4819_GetRSSI_dBm();APRS_ServiceRelease();
            if(gCurrentFunction==FUNCTION_POWER_SAVE){ps_window=false;FUNCTION_Select(FUNCTION_FOREGROUND);}
            accept(&f,rssi,now);return;
        }
        bool c=carrier();
        notification(c);
        if(APRS_WatchStep(&watch,now,true,true,false,true,c && now-watch.start_ms<180u,APRS_IsBusy())==APRS_WATCH_LEAVE){
            /* RF ownership is independent of ADC startup success. */
            watch.active=true;
            APRS_ServiceRelease();
        }
        return;
    }
    if(tx_pending&&due(now,tx_timeout)){state=retries?ST_NO_ACK:ST_BUSY;set_tx_status(APRS_FAILED);}
    if(failure_beep&&gCurrentFunction==FUNCTION_FOREGROUND&&!g_SquelchLost&&!gFlagPrepareTX&&!GPIO_IsPttPressed()&&!gMonitor&&!SerialConfigInProgress()&&gScanStateDir==SCAN_OFF){
        failure_beep=false;AUDIO_PlayBeep(BEEP_TX_BLOCKED_FORCE);voice_until=now_ms()+140u;
        notice_until=now_ms()+2000u;gUpdateDisplay=true;return;
    }
    if(!allowed){if(led_state){if(gCurrentFunction==FUNCTION_TRANSMIT||gCurrentFunction==FUNCTION_FOREGROUND)BK4819_ToggleGpioOut(BK4819_GPIO6_PIN2_GREEN,false);led_state=0;}if(!gAprsSettings.enabled){if(tx_pending||beacon_pending){state=ST_APRS_OFF;if(tx_pending)set_tx_status(APRS_FAILED);else send_notice(false);}beacon_pending=false;ack_expires=0;beep_pending=false;}return;}
    if(gCurrentFunction==FUNCTION_POWER_SAVE){
        if((tx_pending&&due(now,tx_due))||beacon_pending||ack_expires||beep_pending||failure_beep)FUNCTION_Select(FUNCTION_FOREGROUND);
        else return;
    }
    ps_window=false;
    notification(false);now=now_ms();
    if(due(now,battery_due)){BATTERY_Sample(true);battery_due=now+2000u;}
    if(!due(now,voice_until) || carrier())return;
    char source[10];APRS_Frame f;
    if(APRS_SettingsAddress(&gAprsSettings,source)){
        if(ack_expires&&due(now,ack_due)){
            if(!APRS_BuildAck(&f,source,gAprsSettings.path,ack_peer,ack_id)){ack_expires=0;}
            else{int result=send_frame(&f);if(result||due(now,ack_expires)){ack_expires=0;if(result>0)ack_due=voice_until+30000u;}else ack_due=now+1000u;return;}
        }
        if(beacon_pending){
            int result=-1;
            if(build_beacon(&f))result=send_frame(&f);
            if(result){beacon_pending=false;send_notice(result>0);}
            else voice_until=now+1000u;
            gUpdateDisplay=true;return;
        }
        if(tx_pending&&due(now,tx_due)&&retries<3){
            if(!APRS_BuildSms(&f,source,gAprsSettings.path,tx_peer,tx_text,tx_id[0]?tx_id:NULL)){state=ST_INVALID;set_tx_status(APRS_FAILED);return;}
            int result=send_frame(&f);if(result<0){set_tx_status(APRS_FAILED);return;}
            if(result){if(!retries){send_notice(true);tx_timeout=voice_until+90000u;}if(!tx_id[0])set_tx_status(APRS_SENT_NOACK);else{retries++;tx_due=voice_until+30000u;}}else tx_due=now+1000u;
            gUpdateDisplay=true;return;
        }
    }
    if(APRS_WatchStep(&watch,now,true,true,true,false,false,false)==APRS_WATCH_ENTER){
        tune();adc_start();
    }
}
/* Called only after the normal Power Save A/B receive windows. */
bool APRS_ServicePowerSaveWindow(void)
{
    if(ps_window){ps_window=false;return false;}
    if(!eligible() || carrier())return false;
    ps_window=true;
    APRS_WatchStep(&watch,now_ms(),true,true,true,false,false,false);
    tune();adc_start();return true;
}
void APRS_ServiceRefreshUnread(void){unread=APRS_StoreUnread();gUpdateStatus=true;}
