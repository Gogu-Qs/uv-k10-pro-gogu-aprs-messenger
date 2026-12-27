/* SPDX-License-Identifier: Apache-2.0 */
#include "aprs_log.h"
#include <string.h>
#include <stddef.h>
#include "driver/crc.h"

#define LOG_MAGIC 0x314c5041u /* "APL1" - written last */
#define HEADER_SIZE 22u
_Static_assert(HEADER_SIZE + APRS_FRAME_MAX == APRS_LOG_SLOT_SIZE, "APRS log slot");
_Static_assert(APRS_LOG_SLOTS_PER_SECTOR > 0u, "APRS log sector");

/* Every on-flash field is naturally aligned; the trailing struct padding
 * is never stored. Keep the exact existing 22-byte little-endian format. */
typedef struct {
    uint32_t magic, sequence, uptime, frequency;
    int16_t rssi;
    uint16_t length, crc;
} LogHeader;
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ &&
    offsetof(LogHeader,crc)==20 && offsetof(LogHeader,length)==18,
    "APRS log header layout");
static uint16_t log_crc(const LogHeader *h,const APRS_Frame *f)
{
    return CRC_CalculateSeed(f->bytes,f->length,
        CRC_CalculateSeed((const uint8_t*)h+4,16,0xffffu));
}

static uint32_t slot_address(const APRS_Log *l, uint16_t slot)
{
    return l->port.base + (slot / APRS_LOG_SLOTS_PER_SECTOR) * APRS_LOG_SECTOR_SIZE +
           (slot % APRS_LOG_SLOTS_PER_SECTOR) * APRS_LOG_SLOT_SIZE;
}

/* Return -1 on I/O error, 0 for absent/corrupt records, 1 for committed. */
static int read_record(const APRS_Log *l, uint16_t slot, APRS_LogRecord *out)
{
    LogHeader h;
    const uint32_t address = slot_address(l, slot);
    if (!l->port.read(l->port.context, address, &h, HEADER_SIZE)) return -1;
    if (h.magic != LOG_MAGIC) return 0;
    uint16_t length = h.length;
    if (length < 19u || length > APRS_FRAME_MAX) return 0;
    if (!l->port.read(l->port.context, address + HEADER_SIZE, out->frame.bytes, length))
        return -1;
    out->frame.length = length;
    if(log_crc(&h,&out->frame)!=h.crc)return 0;
    APRS_PacketInfo info;
    if (!APRS_DecodePacket(&out->frame, &info)) return 0;
    out->sequence = h.sequence;
    out->uptime_seconds = h.uptime;
    out->frequency_khz = h.frequency;
    out->rssi_dbm = h.rssi;
    return 1;
}

bool APRS_LogOpen(APRS_Log *l, const APRS_LogPort *p)
{
    if (!l) return false;
    l->ready = false;
    if (!p || !p->read || !p->program || !p->erase || p->sectors < 2u ||
        p->sectors > 8u ||
        p->base % APRS_LOG_SECTOR_SIZE ||
        (uint32_t)p->sectors > (UINT32_MAX - p->base) / APRS_LOG_SECTOR_SIZE)
        return false;
    l->port = *p;
    l->slots = (uint16_t)(p->sectors * APRS_LOG_SLOTS_PER_SECTOR);
    l->sequence = 0;
    l->next = 0;
    l->count = 0;
    memset(l->valid, 0, sizeof(l->valid));
    bool found = false;
    for (uint16_t i = 0; i < l->slots; ++i) {
        APRS_LogRecord record;
        const int state = read_record(l, i, &record);
        if (state < 0) return false;
        if (state) {
            l->valid[i / 8] |= 1u << (i % 8);
            ++l->count;
        }
        if (state && (!found || (int32_t)(record.sequence - l->sequence) > 0)) {
            found = true;
            l->sequence = record.sequence;
            l->next = (uint16_t)((i + 1u) % l->slots);
        }
    }
    l->ready = true;
    return true;
}

/* A torn write does not have the commit marker, but its bits cannot be
 * reused without erase. Skip it, preserving earlier records in that sector. */
static int slot_blank(const APRS_Log *l, uint16_t slot)
{
    uint8_t bytes[32];
    for (uint16_t at = 0; at < APRS_LOG_SLOT_SIZE; at += sizeof(bytes)) {
        if (!l->port.read(l->port.context, slot_address(l, slot) + at,
                         bytes, sizeof(bytes))) return -1;
        for (uint8_t i = 0; i < sizeof(bytes); ++i) if (bytes[i] != 0xffu) return 0;
    }
    return 1;
}
_Static_assert(APRS_LOG_SLOT_SIZE % 32u == 0u, "slot blank check");

bool APRS_LogAppend(APRS_Log *l, const APRS_Frame *frame,
                    uint32_t uptime_seconds, uint32_t frequency_khz, int16_t rssi_dbm)
{
    APRS_PacketInfo info;
    if (!l || !l->ready || !APRS_DecodePacket(frame, &info)) return false;
    for (uint16_t n = 0; n < l->slots; ++n) {
        const uint32_t address = slot_address(l, l->next);
        if (l->next % APRS_LOG_SLOTS_PER_SECTOR == 0u) {
            for (uint16_t j=l->next; j<l->next+APRS_LOG_SLOTS_PER_SECTOR; j++) {
                uint8_t bit = 1u << (j % 8);
                if (l->valid[j / 8] & bit) {
                    l->valid[j / 8] &= ~bit;
                    --l->count;
                }
            }
            if (!l->port.erase(l->port.context, address)) goto failure;
        } else {
            const int blank = slot_blank(l, l->next);
            if (blank < 0) goto failure;
            if (!blank) {
                l->next = (uint16_t)((l->next + 1u) % l->slots);
                continue;
            }
        }
        LogHeader h={.magic=LOG_MAGIC,.sequence=l->sequence+1u,
            .uptime=uptime_seconds,.frequency=frequency_khz,.rssi=rssi_dbm,.length=frame->length};
        h.crc=log_crc(&h,frame);
        if (!l->port.program(l->port.context,address+4u,(uint8_t*)&h+4,HEADER_SIZE-4u) ||
            !l->port.program(l->port.context,address+HEADER_SIZE,frame->bytes,frame->length) ||
            !l->port.program(l->port.context,address,&h.magic,4u)) goto failure;
        l->valid[l->next / 8] |= 1u << (l->next % 8);
        ++l->sequence;
        ++l->count;
        l->next = (uint16_t)((l->next + 1u) % l->slots);
        return true;
    }
failure:
    /* The caller must reopen after any uncertain write; do not retry using
     * a stale head pointer. */
    l->ready = false;
    return false;
}

bool APRS_LogRead(const APRS_Log *l, uint16_t index, APRS_LogRecord *out)
{
    if (!l || !l->ready || !out || index >= l->slots) return false;
    uint16_t slot = l->next;
    for (uint16_t n = 0; n < l->slots; ++n) {
        slot = slot ? (uint16_t)(slot - 1u) : (uint16_t)(l->slots - 1u);
        if ((l->valid[slot / 8] & (1u << (slot % 8))) && index-- == 0u)
            return read_record(l, slot, out) == 1;
    }
    return false;
}
