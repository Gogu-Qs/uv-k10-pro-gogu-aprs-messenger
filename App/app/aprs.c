/* Resident APRS RX (UV-K10 Pro port) - see aprs.h.
 *
 * Demodulator ported verbatim from the overlay app App/apps/aprsrx/aprsrx_app.c
 * (Armel F4HWN, Apache-2.0): DC removal, 1625 Hz band-pass, 1200/2200 Hz sliding
 * correlators over one bit, per-tone AGC, 3 slicers each with its DPLL, NRZI,
 * HDLC and FCS. The front-end init state and the two cosine tables, read from
 * the overlay assets there, are baked here as constants (gen_assets.py:
 * 127*cos(2 pi f n / 9600)). The PA4 audio capture (overlay API level 3,
 * app_overlay.c) is replicated here so this module stays self-contained.
 *
 */
#include "app/aprs.h"
#include <string.h>
#ifndef APRS_K10_HOST
#include "py32f0xx.h"
#include "driver/bk4819.h"
#include "audio.h"
#include "functions.h"
#include "misc.h"
#include "radio.h"
#endif

/* ---- sampling ---- */
#define FS              9600u

#define RING_SZ         512u               /* power of two, ~53 ms of 9.6 kHz samples:
                                              longer than a typical sector erase (35 ms) */

/* ---- demodulator (aprsrx test/model_rx.py, class Demod) ---- */
#define BP_B0       5356
#define BP_A1     (-10714)
#define BP_A2       5673
#define AGC_ATT     5
#define AGC_DEC     10
#define PK_MIN      16
#define PLL_STEP    8192
#define PLL_CTR     36864
#define PLL_SHIFT   2
#define NSL         3
#define PRE_BITS    24u

/* ---- AX.25 ---- */
#define FRAME_MAX   330u
#define FRAME_MIN   18u
#define FCS_GOOD    0xF0B8u

/* ---- baked front-end init (overlay DEMOD_INIT / COS1200 / COS2200) ---- */
static const int8_t COS1200[8]  = { 127, 90, 0, -90, -127, -90, 0, 90 };
static const int8_t COS2200[48] = {
     127,  17,-123, -49, 110,  77, -90,-101,  64, 117, -33,-126,
       0, 126,  33,-117, -63, 101,  90, -77,-110,  49, 123, -17,
    -127, -17, 123,  49,-110, -77,  90, 101, -64,-117,  33, 126,
       0,-126, -33, 117,  63,-101, -90,  77, 110, -49,-123,  17,
};

/* the front end shared by the slicers */
typedef struct {
    int32_t  dc;
    int32_t  x1, x2, y1, y2;
    int32_t  im, qm, is, qs;
    int32_t  pm, ps;
    uint32_t r, ks;
    int16_t  ring[8][4];
} dem_t;

/* one slicer: decision weights, DPLL, NRZI, HDLC */
typedef struct {
    int32_t  dprev, phase;
    uint16_t n, crc;
    uint8_t  wa, wb, last;
    uint8_t  sr, ones, byte, nb;
    uint8_t  inframe, hdr;
    uint8_t  bits;
    bool     pre;
    uint8_t  buf[FRAME_MAX];
} sl_t;

/* ---- module state ----
 * The big buffers (2.2 KiB) form one block in .aprs_shared, which the linker
 * script places last in static RAM, right below the stack. An overlay app
 * runs with RX suspended (APRS_ServiceOverlayBegin), and its stack may grow down into
 * them as it grew into this RAM before resident APRS took it: every RX start
 * rebuilds them. The frames themselves are in the flash log, out of reach. */
typedef struct {
    dem_t             dem;              /* persistent demod front-end */
    sl_t              sl[NSL];
    volatile uint16_t ring[RING_SZ];    /* TIM14 ISR -> aprs_drain */
} aprs_rx_ram_t;

#ifdef APRS_K10_HOST
static aprs_rx_ram_t s_ram;
#else
static aprs_rx_ram_t s_ram __attribute__((section(".aprs_shared")));
#endif
_Static_assert(sizeof(aprs_rx_ram_t) == 0x8A0u,
               ".aprs_shared layout changed");

#ifndef APRS_K10_HOST
/* ---- PA4 audio capture, replicated from app_overlay.c (API level 3) ---- */
#define AFC_ADC_CH_PA4  4u
#define AFC_SMP4_POS    12u
#define AFC_SMP8_POS    24u
#define AFC_DAC_BIAS    ((1u << 0) | (1u << 1) | (1u << 2) | (7u << 3))
#define AFC_BIAS_CODE   2048u

static struct {
    uint32_t moder4, dacen, dac, dhr, sqr3, smpr3;
    bool     open;
} afc;

static void afc_select_pa4(void)
{
    ADC1->SMPR3 = (afc.smpr3 & ~(7u << AFC_SMP4_POS)) |
                  (((afc.smpr3 >> AFC_SMP8_POS) & 7u) << AFC_SMP4_POS);
    ADC1->SQR3  = (afc.sqr3 & ~0x1Fu) | AFC_ADC_CH_PA4;
}

static void afc_select_battery(void)
{
    ADC1->SQR3  = afc.sqr3;
    ADC1->SMPR3 = afc.smpr3;
}

static void afc_open(void)
{
    if (afc.open)
        return;
    /* Keep only what is ours: PA4's mode and the DAC clock. Unlike an overlay
     * capture, resident RX stays open from power-on, and meanwhile the rest of
     * GPIOA and APBENR1 moves on (GPS UART on PA9/PA10, USB, backlight timers):
     * restoring whole registers at the stop would roll that back. */
    afc.moder4 = GPIOA->MODER & (3u << 8);
    afc.dacen  = RCC->APBENR1 & RCC_APBENR1_DACEN;
    afc.dac    = DAC1->CR;
    afc.dhr    = DAC1->DHR12R1;
    afc.sqr3   = ADC1->SQR3;
    afc.smpr3  = ADC1->SMPR3;
    afc.open   = true;
    GPIOA->MODER |= 3u << 8;                        /* PA4 analog */
    RCC->APBENR1 |= RCC_APBENR1_DACEN;
    DAC1->CR      = AFC_DAC_BIAS;
    DAC1->DHR12R1 = AFC_BIAS_CODE;
    DAC1->SWTRIGR = 1u;
    afc_select_pa4();
}

/* ---- background sampler state (TIM14 ISR at FS Hz -> ring -> aprs_drain) ---- */
bool gAprsRxActive   = false;          /* drives power-save suppression + main-loop BgPoll */
#ifdef ENABLE_STACK_PROBE
uint8_t gAprsRxStarts;                 /* RX starts: did RX run during an app (stack probe) */
#endif

#endif
static volatile uint16_t s_head;       /* ISR writes */
static uint16_t          s_tail;       /* aprs_drain reads */

static bool              s_retuned;    /* RADIO_SetupRegisters broke audio continuity */

static inline void aprs_push(uint16_t v)
{
    uint16_t h = s_head;
    s_ram.ring[h & (RING_SZ - 1u)] = v;
    s_head = (uint16_t)(h + 1u);
}

#ifndef APRS_K10_HOST
static volatile bool s_rebias;
/* TX or a voice prompt owns PA4 / the DAC: do not sample or decode then. */
static bool aprs_busy_elsewhere(void)
{
    if (gCurrentFunction == FUNCTION_TRANSMIT)
        return true;
#ifdef ENABLE_VOICE
    if (gVoiceWriteIndex)
        return true;
#endif
    return false;
}

#endif
static void aprs_demod_init(void)
{
    for (uint8_t k = 0; k < NSL; k++) {
        sl_t *m = &s_ram.sl[k];
        for (unsigned b = 0; b < sizeof *m; b++) ((uint8_t *)m)[b] = 0;
    }
    s_ram.sl[0].wa = 2; s_ram.sl[0].wb = 3;
    s_ram.sl[1].wa = 1; s_ram.sl[1].wb = 1;
    s_ram.sl[2].wa = 3; s_ram.sl[2].wb = 2;
    for (unsigned b = 0; b < sizeof s_ram.dem; b++) ((uint8_t *)&s_ram.dem)[b] = 0;
    s_ram.dem.dc = 2048 << 4;
    s_ram.dem.pm = 64; s_ram.dem.ps = 64;
}

#ifndef APRS_K10_HOST
/* 9.6 kHz tick: read the previous conversion into the ring, re-select PA4
 * (the firmware steals the ADC for the battery on channel 8 every 500 ms) and
 * start the next one. Pipelined: no EOC busy-wait inside the ISR. */
void TIM14_IRQHandler(void)
{
    TIM14->SR = 0;                                   /* clear update flag */
    if (!gAprsRxActive)
        return;
    if (aprs_busy_elsewhere()) {                     /* PA4/DAC not ours right now */
        s_rebias = true;
        return;
    }
    if (s_rebias) {                                  /* restore our mid-scale DC bias */
        DAC1->DHR12R1 = AFC_BIAS_CODE;
        DAC1->SWTRIGR = 1u;
        s_rebias = false;
    }
    if (ADC1->SR & ADC_SR_EOC)
        aprs_push((uint16_t)(ADC1->DR & 0x0FFFu));
    ADC1->SQR3 = (afc.sqr3 & ~0x1Fu) | AFC_ADC_CH_PA4;
    ADC1->CR2 |= ADC_CR2_SWSTART | ADC_CR2_EXTTRIG;
}

static void afc_close(void)
{
    if (!afc.open)
        return;
    afc.open = false;
    afc_select_battery();
    DAC1->CR      = afc.dac;
    DAC1->DHR12R1 = afc.dhr;
    RCC->APBENR1  = (RCC->APBENR1 & ~RCC_APBENR1_DACEN) | afc.dacen;
    GPIOA->MODER  = (GPIOA->MODER & ~(3u << 8)) | afc.moder4;
}
#endif
/* ---- demodulator (verbatim from aprsrx_app.c) ---- */
static bool callChar(uint8_t c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' '; }

static bool isUI(const uint8_t *f, uint16_t n)
{
    uint16_t end = (uint16_t)(n - 2u), e = 13;
    while (!(f[e] & 1u) && e + 7u < end) e += 7;
    return (f[e] & 1u) && e + 2u < end && f[e + 1] == 0x03u && f[e + 2] == 0xF0u;
}
static APRS_Frame *destination;
static void accept(const sl_t *m)
{
    if (destination) {
        if (!destination->length && m->n <= sizeof destination->bytes) {
            memcpy(destination->bytes, m->buf, m->n);
            destination->length = m->n;
        }
        return;
    }
}
__attribute__((noinline))
static void hdlcBit(sl_t *m, uint8_t b)
{
    if (m->bits < 255u) m->bits++;
    m->sr = (uint8_t)((m->sr >> 1) | (b << 7));
    if (m->sr == 0x7Eu) {
        bool ok = m->inframe && m->n >= FRAME_MIN && m->crc == FCS_GOOD && isUI(m->buf, m->n);
        m->pre  = m->bits == 8u;
        m->bits = 0;
        if (ok) accept(m);
        m->inframe = 1; m->hdr = 1; m->n = 0; m->crc = 0xFFFFu;
        m->ones = m->byte = m->nb = 0;
        return;
    }
    if (b) {
        if (++m->ones > 6u) { m->ones = 7; m->inframe = 0; return; }
    } else {
        if (m->ones == 5u) { m->ones = 0; return; }
        m->ones = 0;
    }
    if (!m->inframe) return;
    m->byte |= (uint8_t)(b << m->nb);
    if (++m->nb == 8u) {
        if (m->n < FRAME_MAX) {
            uint16_t c = m->crc ^ m->byte;
            for (uint8_t i = 0; i < 8u; i++) c = (c & 1u) ? (uint16_t)((c >> 1) ^ 0x8408u) : (uint16_t)(c >> 1);
            m->crc = c;
            if (m->n < 6u && ((m->byte & 1u) || !callChar((uint8_t)(m->byte >> 1)))) m->hdr = 0;
            m->buf[m->n++] = m->byte;
        } else m->inframe = 0;
        m->byte = m->nb = 0;
    }
}

static int32_t mag(int32_t i, int32_t q)
{
    if (i < 0) i = -i;
    if (q < 0) q = -q;
    if (i < q) { int32_t t = i; i = q; q = t; }
    return i + (q >> 2) + (q >> 3);
}

__attribute__((noinline))
static int32_t tone(int32_t i, int32_t q, int32_t *pk)
{
    int32_t mt = mag(i, q), p = *pk;
    p += mt > p ? (mt - p) >> AGC_ATT : -(p >> AGC_DEC);
    if (p < PK_MIN) p = PK_MIN;
    *pk = p;
    return mt;
}

static void front(dem_t *m, int32_t adc, int32_t *a, int32_t *b)
{
    m->dc += ((adc << 4) - m->dc) >> 6;
    int32_t x = adc - (m->dc >> 4);
    int32_t y = (BP_B0 * (x - m->x2) - BP_A1 * m->y1 - BP_A2 * m->y2) >> 14;
    m->x2 = m->x1; m->x1 = x; m->y2 = m->y1; m->y1 = y;

    int16_t *o = m->ring[m->r];
    uint32_t k = m->ks + 12u; if (k >= 48u) k -= 48u;
    int32_t p;
    p = (y * COS1200[m->r]) >> 8;             m->im += p - o[0]; o[0] = (int16_t)p;
    p = (y * COS1200[(m->r + 6u) & 7u]) >> 8; m->qm += p - o[1]; o[1] = (int16_t)p;
    p = (y * COS2200[m->ks]) >> 8;            m->is += p - o[2]; o[2] = (int16_t)p;
    p = (y * COS2200[k]) >> 8;                m->qs += p - o[3]; o[3] = (int16_t)p;
    m->r = (m->r + 1u) & 7u;
    if (++m->ks >= 48u) m->ks = 0;

    int32_t mm = tone(m->im, m->qm, &m->pm), ms = tone(m->is, m->qs, &m->ps);
    *a = mm * m->ps;
    *b = ms * m->pm;
}

static void slice(sl_t *m, int32_t a, int32_t b)
{
    int32_t d = a * m->wa - b * m->wb;
    m->phase += PLL_STEP;
    if ((d > 0) != (m->dprev > 0)) m->phase += (PLL_CTR - m->phase) >> PLL_SHIFT;
    m->dprev = d;
    if (m->phase >= 65536) {
        m->phase -= 65536;
        uint8_t lv = d > 0;
        hdlcBit(m, lv == m->last);
        m->last = lv;
    }
}

/* Drain the sample ring through the demodulator. Past an overrun (a sector
 * erase longer than the ring) the oldest samples are gone: skip to the
 * RING_SZ newest instead of decoding a ring the ISR has lapped. */
static void aprs_drain(void)
{
    const uint16_t head = s_head;           /* volatile snapshot */
    if ((uint16_t)(head - s_tail) > RING_SZ)
        s_tail = (uint16_t)(head - RING_SZ);
    while (s_tail != head) {
        int32_t adc = (int32_t)s_ram.ring[s_tail & (RING_SZ - 1u)];
        s_tail = (uint16_t)(s_tail + 1u);
        int32_t a, b;
        front(&s_ram.dem, adc, &a, &b);
        for (uint8_t k = 0; k < NSL; k++) slice(&s_ram.sl[k], a, b);
    }
}

bool APRS_K10Frame(APRS_Frame *frame)
{
    if (s_retuned) {
        s_retuned = false;
        s_tail = s_head;
        aprs_demod_init();
    }
    frame->length = 0;
    destination = frame;
    aprs_drain();
    destination = NULL;
    return frame->length != 0;
}

#ifndef APRS_K10_HOST
/* Prime the K10 ADC after tuning the hidden FM receiver. */
static void aprs_rx_start(void)
{
    if (gAprsRxActive)
        return;
#ifdef ENABLE_STACK_PROBE
    gAprsRxStarts++;
#endif

    aprs_demod_init();                      /* an app's stack may have used s_ram */
    s_head = s_tail = 0;
    s_rebias = false;
    s_retuned = false;

    /* PA4 joins the audio before the separately gated speaker amplifier. Keep
     * the BK4829 AF output on even while the speaker/squelch stays closed, or
     * the decoder would only see the frame after APP_StartListening() and lose
     * its preamble. The private packet channel always uses FM. */
    afc_open();
    RADIO_SetModulation(MODULATION_FM);

    /* prime the first conversion so the ISR has a result to read on tick 1 */
    ADC1->SQR3 = (afc.sqr3 & ~0x1Fu) | AFC_ADC_CH_PA4;
    ADC1->CR2 |= ADC_CR2_SWSTART | ADC_CR2_EXTTRIG;

    /* TIM14 update interrupt at FS Hz (timer kernel clock = SystemCoreClock) */
    RCC->APBENR2 |= RCC_APBENR2_TIM14EN;
    TIM14->CR1  = 0;
    TIM14->PSC  = 0;
    TIM14->ARR  = (uint16_t)((SystemCoreClock / FS) - 1u);   /* 4999 @ 48 MHz */
    TIM14->CNT  = 0;
    TIM14->SR   = 0;
    TIM14->DIER = TIM_DIER_UIE;
    NVIC_SetPriority(TIM14_IRQn, 2);
    NVIC_EnableIRQ(TIM14_IRQn);
    TIM14->CR1  = TIM_CR1_CEN;

    gAprsRxActive = true;
}

void APRS_RxStart(void)
{
    aprs_rx_start();
}

/* Stop background RX and give PA4 / the ADC / DAC back to the firmware. */
void APRS_RxStop(void)
{
    if (!gAprsRxActive)
        return;
    gAprsRxActive = false;

    TIM14->CR1  = 0;
    TIM14->DIER = 0;
    NVIC_DisableIRQ(TIM14_IRQn);
    RCC->APBENR2 &= ~RCC_APBENR2_TIM14EN;

    afc_close();
}
/* ADC arbitration with the firmware's battery read (ADC1 channel 8, ~every
 * 500 ms). BOARD_ADC_GetBatteryInfo() converts whatever channel is selected and
 * busy-waits for EOS; our 9.6 kHz ISR would otherwise preempt it, force channel
 * 4 (PA4) and make the battery read return the audio mid-scale as a near-empty
 * voltage. So mask the TIM14 interrupt and hand channel 8 back for the duration,
 * then re-arm channel 4. Mirrors the overlay's APP_AfCaptureYieldAdc/Resume.
 *
 * Masking is not enough on its own: every tick ends by starting a PA4
 * conversion, so for ~4.5 us after a tick (54 ADC cycles at PCLK/4, about 4 %
 * of the period) one is still running, and the battery read could end up
 * with its result. Let it land first (bounded: no conversion runs while TX or
 * a voice prompt holds the sampler) and keep it as an audio sample. */
bool APRS_AdcYield(void)
{
    if (!gAprsRxActive)
        return false;
    NVIC_DisableIRQ(TIM14_IRQn);
    for (uint16_t n = 0; !(ADC1->SR & ADC_SR_EOC) && n < 200u; n++) {}
    if (ADC1->SR & ADC_SR_EOC)
        aprs_push((uint16_t)(ADC1->DR & 0x0FFFu));
    afc_select_battery();
    return true;
}

void APRS_AdcResume(void)
{
    afc_select_pa4();
    ADC1->CR2 |= ADC_CR2_SWSTART | ADC_CR2_EXTTRIG;   /* prime a PA4 conversion */
    NVIC_EnableIRQ(TIM14_IRQn);
}

bool APRS_IsBusy(void)
{
    if (!gAprsRxActive)
        return false;
    for (uint8_t k = 0; k < NSL; k++) {
        const sl_t *m = &s_ram.sl[k];
        if ((m->pre && m->bits < PRE_BITS) || (m->inframe && m->n && m->hdr))
            return true;
    }
    return false;
}

/* A tuner change creates an arbitrary phase/amplitude jump and may also move
 * to an entirely different signal. Never join samples from two watched slots
 * into one Bell-202/HDLC stream. The reset is deferred to APRS_K10Frame(), after
 * RADIO_SetupRegisters() has finished touching the receive path. */
void APRS_OnRadioRetune(void)
{
    if (gAprsRxActive)
        s_retuned = true;
}


#endif
