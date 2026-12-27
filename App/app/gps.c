/* Copyright 2026 Johan Denoyer (F4WAT) - https://github.com/jdenoy
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 *     Unless required by applicable law or agreed to in writing, software
 *     distributed under the License is distributed on an "AS IS" BASIS,
 *     WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *     See the License for the specific language governing permissions and
 *     limitations under the License.
 */

#include "external/printf/printf.h"
#include <string.h>

#include "py32f071_ll_bus.h"
#include "py32f071_ll_dma.h"
#include "py32f071_ll_gpio.h"
#include "py32f071_ll_system.h"
#include "py32f071_ll_rcc.h"
#include "py32f071_ll_usart.h"

#include "app/gps.h"
#include "driver/bk4819.h"
#include "driver/keyboard.h"
#include "misc.h"
#include "scheduler.h"
#include "driver/py25q16.h"
#include "driver/crc.h"
#include "fw_assets.h"
#include "settings.h"

#define GPS_USART        USART1
/* GNSS supply GPS_EN: BK4829 pin 2, REG_33 bit 0. The stock firmware drives
 * it from FUN_08018de0 (on) / FUN_08019018 (off) as FUN_08017e48(6, x),
 * whose mask is 0x40 >> 6 = 0x01. */
#define GPS_POWER_PIN    BK4819_K10_GPS_EN
#define GPS_DMA_CHANNEL  LL_DMA_CHANNEL_2   // free on the K10: ENABLE_UART is off
#define GPS_BAUD_SWITCH  4u                 // 2 s without a valid sentence: try the next rate
#define GPS_FIX_MAX_AGE_10MS 300u            // RMC is normally emitted once per second
#define GPS_FIX_WAIT_10MS    120u            // one RMC period, plus the sentence time

/* Auto-baud like the stock firmware (FUN_0801a7c0, table at 0x0801DF54 =
 * 115200, 9600, 38400), the ATGM336H factory rate (9600) first. */
static const uint32_t gpsBauds[] = { 9600u, 115200u, 38400u };
#define GPS_ABSENT_500MS (GPS_BAUD_SWITCH * (uint8_t)ARRAY_SIZE(gpsBauds))  // every rate tried: "NO GPS"
static uint8_t gpsBaudIdx;
static bool    gpsConfigured;               // valid NMEA at the current rate
static uint32_t gpsFixUpdated10ms;           // last valid RMC position
static uint32_t gpsLastPoll10ms;              // detects an untrustworthy DMA backlog
static uint32_t time_tick, utc_seconds;
static uint32_t gpsRmcSequence;               // every checksum-valid RMC, fix or no fix
enum { GPS_PRESENCE_UNKNOWN = 0, GPS_PRESENCE_PRESENT, GPS_PRESENCE_ABSENT };
static uint8_t gpsPresence;
static bool    gpsProbeOnly;                 // detection while the saved setting is OFF
static bool    gpsSky;                       // an overlay wants GSA + GSV too (GPS Info)
static char   *gpsSink;                      // GPS_ReadLine: where the next sentence goes
static uint8_t gpsSinkLen;
static bool    gpsHwRunning;
static bool    gpsSerialBorrowed;
static bool    gpsSerialRestoreHw;
static uint16_t gpsSerialReadPos;
static uint32_t gpsSerialBaud;

/* Sentence filters ($PCAS03: GGA, GLL, GSA, GSV, RMC, VTG, ZDA, ANT). The
 * stock only turns GSV off ($PCAS03,1,1,1,0,1,1,1,1*03). Keep just GGA and
 * RMC: less traffic at 115200, fewer lost sentences. GPS Info adds GSA (the
 * satellites of the fix) and GSV (every satellite in view), about 650 B/s
 * with GPS + BeiDou, within the 960 B/s of 9600 baud. */
static const uint8_t gpsCommands[][29] FW_ASSET = {
    {0xba,0xce,0,0,6,7,0,0,6,7},
    "$PCAS04,3*1A\r\n",
    "$PCAS03,1,0,0,0,1,0,0,0*02\r\n",
    "$PCAS03,1,0,1,1,1,0,0,0*02\r\n"
};

gps_t gGps;

static uint8_t  gpsDma[512];               // ~44 ms of 115200 baud between two polls
static uint16_t gpsReadPos;
static char     gpsLine[GPS_LINE_MAX];      // NMEA max 82 chars + margin
static uint8_t  gpsLineLen;
static uint8_t  gpsSilence500ms;


// ---------------------------------------------------------------------------
// UART + DMA (same circular-DMA scheme as driver/uart.c)

/* GNSS and K-plug use the same pins, USART, DMA channel and receive ring.
 * Keep their hardware setup in one resident copy; only baud and DMA priority
 * differ. The caller owns module power and its protocol read position. */
static void GPS_UartStart(uint32_t baud, uint32_t priority)
{
    LL_IOP_GRP1_EnableClock(LL_IOP_GRP1_PERIPH_GPIOA);
    LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMA1);
    LL_APB1_GRP2_EnableClock(LL_APB1_GRP2_PERIPH_SYSCFG);
    LL_APB1_GRP2_EnableClock(LL_APB1_GRP2_PERIPH_USART1);

    LL_GPIO_InitTypeDef gpio;
    LL_GPIO_StructInit(&gpio);
    gpio.Pin        = LL_GPIO_PIN_9 | LL_GPIO_PIN_10;   // PA9 TX, PA10 RX
    gpio.Mode       = LL_GPIO_MODE_ALTERNATE;
    gpio.Alternate  = LL_GPIO_AF1_USART1;
    gpio.Speed      = LL_GPIO_SPEED_FREQ_HIGH;
    gpio.OutputType = LL_GPIO_OUTPUT_PUSHPULL;
    gpio.Pull       = LL_GPIO_PULL_UP;                  // idle high when no module
    LL_GPIO_Init(GPIOA, &gpio);

    LL_DMA_DisableChannel(DMA1, GPS_DMA_CHANNEL);
    LL_DMA_InitTypeDef dma;
    LL_DMA_StructInit(&dma);
    dma.Direction              = LL_DMA_DIRECTION_PERIPH_TO_MEMORY;
    dma.Mode                   = LL_DMA_MODE_CIRCULAR;
    dma.PeriphOrM2MSrcAddress  = LL_USART_DMA_GetRegAddr(GPS_USART);
    dma.PeriphOrM2MSrcIncMode  = LL_DMA_PERIPH_NOINCREMENT;
    dma.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_BYTE;
    dma.MemoryOrM2MDstAddress  = (uint32_t)gpsDma;
    dma.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_BYTE;
    dma.MemoryOrM2MDstIncMode  = LL_DMA_MEMORY_INCREMENT;
    dma.NbData                 = sizeof(gpsDma);
    dma.Priority               = priority;
    LL_DMA_Init(DMA1, GPS_DMA_CHANNEL, &dma);
    LL_SYSCFG_SetDMARemap(DMA1, GPS_DMA_CHANNEL, LL_SYSCFG_DMA_MAP_USART1_RD);

    LL_APB1_GRP2_ForceReset(LL_APB1_GRP2_PERIPH_USART1);
    LL_APB1_GRP2_ReleaseReset(LL_APB1_GRP2_PERIPH_USART1);

    LL_USART_InitTypeDef usart;
    LL_USART_StructInit(&usart);
    usart.BaudRate          = baud;
    usart.TransferDirection = LL_USART_DIRECTION_TX_RX;
    LL_USART_Init(GPS_USART, &usart);
    /* BRR is set by LL_USART_Init() from LL_RCC_GetSystemClocksFreq() (PCLK1),
     * which now reads the real 48 MHz since HSE_VALUE is defined to the true
     * 16 MHz crystal (HSE x 3 = 48; see the uv-k10-pro-clock-48-72 study and
     * the global define in the top CMakeLists). "9600" -> BRR 5000, correct.
     * The earlier manual BRR override, needed while HSE_VALUE was the wrong
     * 24 MHz (clock read as 72), is no longer required. Oversampling 16 (LL). */
    LL_USART_EnableDMAReq_RX(GPS_USART);
    LL_DMA_EnableChannel(DMA1, GPS_DMA_CHANNEL);
    LL_USART_Enable(GPS_USART);
}

static const uint8_t *gpsTx;
static volatile uint8_t gpsRemaining;
enum { QUERY_NAV, WAIT_NAV, SET_FILTER, SEND_AID, CONFIG_DONE, REFILTER };
static uint8_t gpsStage, navWait, navLen;
static uint32_t navReply[14];

void USART1_IRQHandler(void)
{
    if (gpsRemaining) {
        LL_USART_TransmitData8(GPS_USART, *gpsTx++);
        gpsRemaining--;
    }
    if (!gpsRemaining) LL_USART_DisableIT_TXE(GPS_USART);
}

static void GPS_HwStart(void)
{
    LL_USART_DisableIT_TXE(GPS_USART);
    gpsRemaining = 0;
    BK4819_K10SetSupply(GPS_POWER_PIN, true);   // power the module
    gpsReadPos = 0;
    gpsLastPoll10ms = SCHEDULER_GetTick10ms();
    gpsStage = QUERY_NAV;
    navLen = 0;
    gpsLineLen = 0;
    gpsConfigured = false;
    GPS_UartStart(gpsBauds[gpsBaudIdx], LL_DMA_PRIORITY_MEDIUM);
    gpsHwRunning = true;
}

static void GPS_HwStop(void)
{
    LL_USART_DisableIT_TXE(GPS_USART);
    gpsRemaining = 0;
    LL_USART_Disable(GPS_USART);
    LL_DMA_DisableChannel(DMA1, GPS_DMA_CHANNEL);
    BK4819_K10SetSupply(GPS_POWER_PIN, false);  // module off: no current draw
    gpsHwRunning = false;
}

/* The overlay K-plug service owns USART1 only while the normal foreground
 * loop is suspended.  Reuse gpsDma: it is otherwise idle once the module is
 * powered down, and its 512 bytes are a better ring than allocating another
 * resident buffer for one app. */
static void GPS_ResetData(void);
bool GPS_SerialAcquire(uint32_t baud)
{
    if (gpsSerialBorrowed && (baud == 0u || baud == gpsSerialBaud))
        return true;
    if (baud == 0u)
        baud = 38400u;

    if (!gpsSerialBorrowed) {
        gpsSerialRestoreHw = gpsHwRunning;
        if (gpsHwRunning)
            GPS_HwStop();
        else
            BK4819_K10SetSupply(GPS_POWER_PIN, false);
        gpsSerialBorrowed = true;
    } else {
        LL_USART_Disable(GPS_USART);
        LL_DMA_DisableChannel(DMA1, GPS_DMA_CHANNEL);
    }
    gpsSerialReadPos = 0u;
    GPS_UartStart(baud, LL_DMA_PRIORITY_HIGH);
    gpsSerialBaud = baud;
    return true;
}

uint16_t GPS_SerialRead(void *buffer, uint16_t size)
{
    if (!gpsSerialBorrowed || buffer == NULL)
        return 0u;
    uint8_t *out = buffer;
    uint16_t count = 0u;
    uint16_t write = (uint16_t)(sizeof(gpsDma) -
        LL_DMA_GetDataLength(DMA1, GPS_DMA_CHANNEL));
    if (write == sizeof(gpsDma))
        write = 0u;
    __COMPILER_BARRIER();
    while (count < size && gpsSerialReadPos != write) {
        out[count++] = gpsDma[gpsSerialReadPos++];
        if (gpsSerialReadPos == sizeof(gpsDma))
            gpsSerialReadPos = 0u;
    }
    return count;
}

bool GPS_SerialWrite(const void *buffer, uint16_t size)
{
    if (!gpsSerialBorrowed || (buffer == NULL && size != 0u))
        return false;
    const uint8_t *data = buffer;
    while (size--) {
        uint32_t timeout = 100000u;
        while (!LL_USART_IsActiveFlag_TXE(GPS_USART) && --timeout) {}
        if (timeout == 0u)
            return false;
        LL_USART_TransmitData8(GPS_USART, *data++);
    }
    uint32_t timeout = 100000u;
    while (!LL_USART_IsActiveFlag_TC(GPS_USART) && --timeout) {}
    return timeout != 0u;
}

void GPS_SerialRelease(void)
{
    if (!gpsSerialBorrowed)
        return;
    LL_USART_Disable(GPS_USART);
    LL_DMA_DisableChannel(DMA1, GPS_DMA_CHANNEL);
    gpsSerialBorrowed = false;
    gpsSerialBaud = 0u;
    if (gpsSerialRestoreHw) {
        GPS_ResetData();
        GPS_HwStart();
    }
    gpsSerialRestoreHw = false;
}

static bool GPS_FixIsRecent(void)
{
    return gGps.state == GPS_STATE_FIX &&
           SCHEDULER_GetTick10ms() - gpsFixUpdated10ms <= GPS_FIX_MAX_AGE_10MS;
}

static uint32_t gps_epoch(void);
#include "gps_last.inc"
#include "gps_aid.inc"
#include "gps_rtc.inc"

static void GPS_ResetData(void)
{
    const uint8_t en = gGps.enabled, tz = gGps.tz, dst = gGps.dst;
    memset(&gGps, 0, sizeof(gGps));
    gGps.lat = lastGps.lat;
    gGps.lon = lastGps.lon;
    gGps.enabled = en;
    gGps.tz      = tz;
    gGps.dst     = dst;
    gGps.state   = en ? GPS_STATE_WAIT : GPS_STATE_OFF;
    gpsFixUpdated10ms = 0;
    gpsSilence500ms = 0;
}

// ---------------------------------------------------------------------------
// Settings: the record at K10_GPS_ADDR (SETTINGS_FetchGps / SETTINGS_SaveGps).

void GPS_SaveSettings(void)
{
    const gps_settings_t s = { gGps.enabled, gGps.tz, gGps.dst };
    SETTINGS_SaveGps(&s);
}

/* Tagged byte in the settings bank, separate from the stock GNSS record. */
#define CLOCK_ADDR 0xA19Cu
uint8_t gClockMode;
void GPS_SaveClockMode(uint8_t mode)
{
    if (mode>2 || mode==gClockMode) return;
    gClockMode=mode;
    uint8_t record=0xC0u+mode;
    PY25Q16_WriteBuffer(CLOCK_ADDR,&record,1,false);
}

void GPS_Init(void)
{
    PY25Q16_ReadBuffer(CLOCK_ADDR,&gClockMode,1);
    gClockMode-=0xC0u;
    if (gClockMode>2) gClockMode=1;
    rtc_start();
    gps_last_load();
    NVIC_SetPriority(USART1_IRQn, 3);
    NVIC_EnableIRQ(USART1_IRQn);
    gps_settings_t s;
    SETTINGS_FetchGps(&s);
    gGps.enabled = s.enabled;
    gGps.tz      = s.tz;
    gGps.dst     = s.dst;

    /* Escape hatch: EXIT held at power-on keeps the GNSS, including the
     * presence probe, off for this session (not saved). */
    const bool skipGps = KEYBOARD_Poll() == KEY_EXIT;
    if (skipGps)
        gGps.enabled = 0;

    gpsPresence = GPS_PRESENCE_UNKNOWN;
    gpsProbeOnly = false;
    GPS_ResetData();
    if (gGps.enabled)
        GPS_HwStart();
    else if (!skipGps) {
        /* K10 Basic has no GNSS module.  Probe it in the background even when
         * the user setting is OFF; the GPS menus will display N/A if no valid
         * NMEA is heard at any of the stock baud rates. */
        gpsProbeOnly = true;
        GPS_HwStart();
    }
}

void GPS_SetEnabled(bool on)
{
    if (on && gpsPresence == GPS_PRESENCE_ABSENT)
        return;
    if ((gGps.enabled != 0) == on)
        return;
    gpsProbeOnly = false;
    gGps.enabled = on;
    GPS_ResetData();
    if (on)
        GPS_HwStart();
    else
        GPS_HwStop();
    GPS_SaveSettings();
}

// ---------------------------------------------------------------------------
// NMEA

// Start of comma-separated field n (0 = sentence name), or NULL.
static const char *GPS_Field(uint8_t n)
{
    const char *p = gpsLine;
    while (n) {
        if (*p == '\0' || *p == '*')
            return NULL;
        if (*p++ == ',')
            n--;
    }
    return (*p == ',' || *p == '*' || *p == '\0') ? NULL : p;   // empty field
}

static uint8_t GPS_Num2(const char *p)
{
    return (uint8_t)((p[0] - '0') * 10 + (p[1] - '0'));
}

static bool GPS_IsDigits(const char *p, uint8_t n)
{
    while (n--)
        if (*p < '0' || *p++ > '9')
            return false;
    return true;
}

// "ddmm.mmmm" / "dddmm.mmmm" to micro-degrees.
static int32_t GPS_Coord(const char *p, char hemi)
{
    uint32_t ip = 0, frac = 0, scale = 10000;
    while (*p >= '0' && *p <= '9')
        ip = ip * 10 + (uint32_t)(*p++ - '0');
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9' && scale > 1) {
            scale /= 10;
            frac += (uint32_t)(*p++ - '0') * scale;
        }
    }
    const uint32_t minE4 = (ip % 100) * 10000 + frac;            // minutes x 10^4
    const int32_t  v     = (int32_t)((ip / 100) * 1000000 + minE4 * 100 / 60);
    return (hemi == 'S' || hemi == 'W') ? -v : v;
}

static void GPS_ParseLine(void)
{
    // Checksum: XOR of everything between '$' and '*'.
    char *star = strchr(gpsLine, '*');
    if (star == NULL || star[1] == '\0' || star[2] == '\0') {
        return;
    }
    uint8_t sum = 0;
    for (const char *p = gpsLine; p < star; p++)
        sum ^= (uint8_t)*p;
    uint8_t rx = 0;
    for (uint8_t i = 1; i <= 2; i++) {
        const char c = star[i];
        rx = (uint8_t)(rx << 4) | (uint8_t)(c <= '9' ? c - '0' : (c & 0xDF) - 'A' + 10);
    }
    if (rx != sum || strlen(gpsLine) < 6)
        return;
    if (gpsSink) {
        // GPS_ReadLine: hand this checked sentence over; GPS_Poll stops after it.
        gpsSinkLen = (uint8_t)strlen(gpsLine);
        memcpy(gpsSink, gpsLine, gpsSinkLen + 1u);
    }

    gpsPresence = GPS_PRESENCE_PRESENT;
    if (gpsProbeOnly) {
        /* Presence is all the OFF-state probe needed.  Do not leave the
         * module powered or alter the live OFF state. */
        gpsProbeOnly = false;
        GPS_HwStop();
        gGps.state = GPS_STATE_OFF;
        return;
    }

    gpsSilence500ms = 0;
    gpsConfigured = true;
    if (gGps.state == GPS_STATE_WAIT || gGps.state == GPS_STATE_ABSENT)
        gGps.state = GPS_STATE_SEARCH;

    const char *type = gpsLine + 2;   // talker GP/GN/BD/GL... ignored
    const char *f;

    if (strncmp(type, "RMC", 3) == 0) {
        const char *t = GPS_Field(1), *d = GPS_Field(9);
        f = GPS_Field(2);
        const bool fix = f && *f == 'A';
        if (fix && t && d && GPS_IsDigits(t, 6) && GPS_IsDigits(d, 6)) {
            gGps.hour  = GPS_Num2(t);
            gGps.min   = GPS_Num2(t + 2);
            gGps.sec   = GPS_Num2(t + 4);
            gGps.day   = GPS_Num2(d);
            gGps.month = GPS_Num2(d + 2);
            gGps.year  = 2000 + GPS_Num2(d + 4);
            gGps.timeValid = gGps.month >= 1 && gGps.month <= 12 && gGps.day >= 1 &&
                gGps.day <= 31 && gGps.hour < 24 && gGps.min < 60 && gGps.sec < 60;
            if (gGps.timeValid) {
                uint32_t epoch=gps_epoch();
                if(epoch) {
                    utc_seconds=epoch-1451606400u;
                    time_tick=SCHEDULER_GetTick10ms();
                }
            }
        }
        const char *la = GPS_Field(3), *ns = GPS_Field(4), *lo = GPS_Field(5), *ew = GPS_Field(6);
        if (fix && la && ns && lo && ew) {
            gGps.lat   = GPS_Coord(la, *ns);
            gGps.lon   = GPS_Coord(lo, *ew);
            gGps.state = GPS_STATE_FIX;
            gpsFixUpdated10ms = SCHEDULER_GetTick10ms();
        } else {
            gGps.state = GPS_STATE_SEARCH;
        }
        gpsRmcSequence++;
    } else if (strncmp(type, "GGA", 3) == 0) {
        uint8_t n = 0;
        f = GPS_Field(7);   // satellites in use
        while (f && *f >= '0' && *f <= '9')
            n = (uint8_t)(n * 10 + (*f++ - '0'));
        gGps.sats = n;

        f = GPS_Field(9);   // altitude above mean sea level, metres ("123.4")
        if (f) {
            const bool neg = *f == '-';
            int32_t a = 0;
            if (neg)
                f++;
            while (*f >= '0' && *f <= '9' && a < 30000)
                a = a * 10 + (*f++ - '0');
            gGps.alt = (int16_t)(neg ? -a : a);
        }
    }
}

static uint16_t GPS_DmaWritePos(void)
{
    /* NDTR counts down to 0 and reloads: a read of 0 maps to index 0. */
    return (uint16_t)((sizeof(gpsDma) -
                       LL_DMA_GetDataLength(DMA1, GPS_DMA_CHANNEL)) % sizeof(gpsDma));
}

/* One command at a time, only after a checksum-valid NMEA sentence.
 * TXE interrupts keep reception and the radio loop running at 9600 baud. */
static void GPS_Configure(void)
{
    static uint8_t command[29];
    if (!gpsConfigured || gpsRemaining || gpsStage == CONFIG_DONE) return;
    if (gpsStage == SEND_AID) {
        if (gGps.state == GPS_STATE_FIX) { gpsStage = CONFIG_DONE; return; }
        if (!gGps.timeValid || !utc_seconds) return;
        gps_build_aid(utc_seconds + 1451606400u);
        gpsTx = (const uint8_t *)aid + 2;
        gpsRemaining = 66;
        gpsStage = CONFIG_DONE;
    } else {
        unsigned row = gpsStage;
        uint8_t length;
        if (row == QUERY_NAV) {
            navWait = 2;
            gpsStage = WAIT_NAV;
            length = 10;
        } else if (row == WAIT_NAV) {
            if (navWait) return;
            gpsStage = SET_FILTER;
            length = sizeof("$PCAS04,3*1A\r\n")-1;
        } else {
            row = 2 + gpsSky;
            gpsStage = gpsStage == REFILTER ? CONFIG_DONE : SEND_AID;
            length = sizeof(command)-1;
        }
        FW_ASSETS_COPY(command, gpsCommands[row]);
        gpsTx = command;
        gpsRemaining = length;
    }
    LL_USART_EnableIT_TXE(GPS_USART);
}

void GPS_Poll(void)
{
    if (!gpsHwRunning || gpsSerialBorrowed) return;
    GPS_Configure();
    uint32_t now = SCHEDULER_GetTick10ms();
    if (now - gpsLastPoll10ms > GPS_FIX_MAX_AGE_10MS) {
        /* DMA data left by a long-running overlay has no timestamp. */
        gpsReadPos = GPS_DmaWritePos();
        gpsLineLen = 0;
    }
    gpsLastPoll10ms = now;
    const uint16_t writePos = GPS_DmaWritePos();
    while (gpsReadPos != writePos) {
        const char c = (char)gpsDma[gpsReadPos];
        gpsReadPos = (uint16_t)((gpsReadPos + 1) % sizeof(gpsDma));

        /* CFG-NAVX response, 44-byte payload. Align the length at word 1. */
        if (gpsStage == WAIT_NAV && (navLen || (uint8_t)c == 0xba)) {
            ((uint8_t *)navReply)[2 + navLen++] = c;
            if (navLen == 54) {
                navLen = 0;
                if (navReply[0] == 0xceba0000u && navReply[1] == 0x0706002cu &&
                    gps_sum(navReply, 12) == navReply[13] &&
                    ((uint8_t *)navReply)[8+13] == 3) gpsStage = SET_FILTER;
            }
            continue;
        }
        if (c == '$') {
            gpsLineLen = 0;
            gpsLine[0] = '\0';
        } else if (c == '\r' || c == '\n') {
            if (gpsLineLen) {
                gpsLine[gpsLineLen] = '\0';
                GPS_ParseLine();
                gpsLineLen = 0;
                if (gpsSink && gpsSinkLen)
                    break;   // GPS_ReadLine got its sentence: leave the rest queued
            }
        } else if (gpsLineLen < sizeof(gpsLine) - 1) {
            gpsLine[gpsLineLen++] = c;
        } else {
            gpsLineLen = 0;   // overlong: drop the sentence
        }
    }
}

bool GPS_GetPosition(int32_t *lat, int32_t *lon)
{
    /* No module (K10 Basic) or one gone silent: the receiver is stopped or
     * mute, so waiting for an RMC would only cost 1.2 s per request. */
    if (lat == NULL || lon == NULL || !gGps.enabled ||
        gpsPresence == GPS_PRESENCE_ABSENT || gGps.state == GPS_STATE_ABSENT)
        return false;

    /* An overlay that asks rarely (the APRS TX beacon timer) leaves the
     * 512-byte DMA ring unread for minutes. Its contents have no arrival
     * timestamp: if the receiver went silent, parsing its last old RMC now
     * would make that position look fresh. Drop an untrustworthy backlog and
     * accept only an RMC received after this request. */
    const uint32_t now = SCHEDULER_GetTick10ms();
    const bool staleBacklog = now - gpsLastPoll10ms > GPS_FIX_MAX_AGE_10MS;
    uint32_t rmcSequence = gpsRmcSequence;

    if (staleBacklog) {
        /* Wait below even while the module is undetected (an overlay took the
         * foreground before its first valid sentence, and the probe concludes
         * only in the main loop): a request that comes rarely would otherwise
         * drop the backlog every time and never recognise the module. */
        gpsReadPos = GPS_DmaWritePos();
        gpsLineLen = 0;
    } else {
        GPS_Poll();
        if (GPS_FixIsRecent()) {
            *lat = gGps.lat;
            *lon = gGps.lon;
            return true;
        }
        /* A current no-fix RMC is authoritative, and a module still undetected
         * (WAIT) is not worth waiting for. Waiting is useful only when the
         * previous fix merely aged while the stream stayed between RMCs. */
        if (gGps.state != GPS_STATE_FIX)
            return false;
        rmcSequence = gpsRmcSequence;
    }

    const uint32_t start = SCHEDULER_GetTick10ms();
    while (gpsRmcSequence == rmcSequence &&
           SCHEDULER_GetTick10ms() - start < GPS_FIX_WAIT_10MS)
        GPS_Poll();

    /* No new RMC for a whole period: the old fix is lost and the next call
     * must not spend another 1.2 s waiting for the same silent receiver. */
    if (gpsRmcSequence == rmcSequence) {
        if (gGps.state == GPS_STATE_FIX)
            gGps.state = GPS_STATE_SEARCH;
        return false;
    }
    if (!GPS_FixIsRecent())
        return false;

    *lat = gGps.lat;
    *lon = gGps.lon;
    return true;
}

void GPS_SetSky(bool sky)
{
    if (gpsSky == sky)
        return;
    gpsSky = sky;
    if (gpsStage >= SEND_AID) gpsStage = gpsStage == SEND_AID ? SET_FILTER : REFILTER;
}

int16_t GPS_ReadLine(char *line, bool sky)
{
    if (line == NULL || !gGps.enabled || gpsPresence == GPS_PRESENCE_ABSENT ||
        gGps.state == GPS_STATE_ABSENT)
        return -1;
    GPS_SetSky(sky);
    gpsSink = line;
    gpsSinkLen = 0;
    GPS_Poll();
    gpsSink = NULL;
    const uint8_t len = gpsSinkLen;
    gpsSinkLen = 0;
    return len;
}

uint8_t GPS_StatusIcon(void)
{
    if (!gGps.enabled || gpsPresence != GPS_PRESENCE_PRESENT)
        return GPS_ICON_NONE;
    if (GPS_FixIsRecent())
        return GPS_ICON_FIX;
    return GPS_ICON_NO_FIX;
}

bool GPS_IsPresent(void)
{
    return gpsPresence == GPS_PRESENCE_PRESENT;
}

bool GPS_IsAbsent(void)
{
    return gpsPresence == GPS_PRESENCE_ABSENT;
}

void GPS_Tick500ms(void)
{
    if (navWait) navWait--;
    rtc_poll();
    // Redraw the status bar only when the marker changes.
    static uint8_t shownIcon = 0xFF;
    const uint8_t icon = GPS_StatusIcon();
    if (icon != shownIcon) {
        shownIcon = icon;
        gUpdateStatus = true;
    }
    if (!gGps.enabled && !gpsProbeOnly)
        return;
    if (gpsSilence500ms < 255)
        gpsSilence500ms++;

    if (gpsSilence500ms == GPS_ABSENT_500MS) {
        if (gpsProbeOnly && gpsPresence == GPS_PRESENCE_UNKNOWN) {
            /* Only terminate an OFF-mode probe. With GPS enabled a slow
             * startup must not cut power after the first baud sweep. */
            /* A complete auto-baud pass found no valid sentence: this is a
             * K10 Basic (or a missing/dead module).  Stop probing; the GPS
             * menu values and side-key actions will now report N/A. */
            gpsPresence = GPS_PRESENCE_ABSENT;
            gpsProbeOnly = false;
            GPS_HwStop();
            gGps.state = gGps.enabled ? GPS_STATE_ABSENT : GPS_STATE_OFF;
            gUpdateStatus = true;
            gUpdateDisplay = true;
            return;
        }
        // Nothing understood at any rate: no module, unpowered or dead.
        GPS_ResetData();
        gpsSilence500ms = GPS_ABSENT_500MS;
        gGps.state = GPS_STATE_ABSENT;
    }
    if (gpsSilence500ms >= GPS_BAUD_SWITCH && (gpsSilence500ms % GPS_BAUD_SWITCH) == 0) {
        // Keep cycling the rates, like the stock, so a late module is found.
        gpsBaudIdx = (uint8_t)((gpsBaudIdx + 1) % ARRAY_SIZE(gpsBauds));
        GPS_HwStart();
    }
    if (gpsSilence500ms > 2 * GPS_ABSENT_500MS)
        gpsSilence500ms = GPS_ABSENT_500MS;   // stay "absent", keep cycling
}

// ---------------------------------------------------------------------------
// Local time settings (the GpsTZ and GpsDST menus)

/* High word: local days since 2016-01-01. Low word: one-based minute.
 * Zero day retains legacy time-only records. Bit 31 tags log timestamps. */
uint32_t LocalStamp(void)
{
    if (!utc_seconds) return 0;
    uint32_t local=utc_seconds+(SCHEDULER_GetTick10ms()-time_tick)/100u
                   +60*(GPS_TzMinutes()+60*gGps.dst);
    return ((local/86400u)<<16) | (1u+local/60u%1440u);
}
uint16_t LocalMinute(void) { return (uint16_t)LocalStamp(); }

void FormatDay(char *out, uint16_t day)
{
    unsigned y,m,d;
    calendar(day+5844u,&y,&m,&d);
    snprintf(out,11,"%02u/%02u/%04u",d+1,m,y);
}

int16_t GPS_TzMinutes(void)
{
    return SETTINGS_GpsTzMinutes(gGps.tz);
}
