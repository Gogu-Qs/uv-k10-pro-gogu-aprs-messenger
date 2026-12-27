/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app/aprs/aprs_core.h"
#include "app/aprs/aprs_log.h"
#include "app/aprs/aprs_watch.h"

#define SIM_SECTORS 2u
static uint8_t flash[SIM_SECTORS * APRS_LOG_SECTOR_SIZE];
static int fail_program = -1;
static bool read_flash(void *ctx, uint32_t addr, void *out, size_t n)
{
    (void)ctx;
    assert(addr + n <= sizeof(flash));
    memcpy(out, flash + addr, n);
    return true;
}
static bool program_flash(void *ctx, uint32_t addr, const void *in, size_t n)
{
    (void)ctx;
    assert(addr + n <= sizeof(flash));
    const uint8_t *p = in;
    if (fail_program == 0) {
        /* Emulate a power interruption halfway into a write. */
        n /= 2u;
        for (size_t i = 0; i < n; ++i) flash[addr + i] &= p[i];
        return false;
    }
    if (fail_program > 0) --fail_program;
    for (size_t i = 0; i < n; ++i) {
        assert((flash[addr + i] & p[i]) == p[i]);
        flash[addr + i] &= p[i];
    }
    return true;
}
static bool erase_flash(void *ctx, uint32_t addr)
{
    (void)ctx;
    assert(addr % APRS_LOG_SECTOR_SIZE == 0u && addr + APRS_LOG_SECTOR_SIZE <= sizeof(flash));
    memset(flash + addr, 0xff, APRS_LOG_SECTOR_SIZE);
    return true;
}

int main(void)
{
    char address[APRS_ADDRESS_MAX + 1u];
    assert(APRS_NormalizeAddress("ta4ccg-06", address) && !strcmp(address, "TA4CCG-6"));
    assert(APRS_NormalizeAddress("a1abc-0", address) && !strcmp(address, "A1ABC"));
    assert(!APRS_NormalizeAddress("TA4CCG-16", address));
    assert(!APRS_NormalizeAddress("TA4CCG-", address));
    assert(!APRS_NormalizeAddress("CALLSIGN", address));
    assert(!APRS_NormalizeAddress(" ", address));

    APRS_Settings s;
    APRS_SettingsDefaults(&s);
    assert(!s.enabled && s.ack && s.beep && s.led);
    assert(!APRS_SettingsAddress(&s, address));
    strcpy(s.callsign, "TA4CCG"); s.ssid = 6; s.enabled = true;
    assert(APRS_SettingsAddress(&s, address) && !strcmp(address, "TA4CCG-6"));
    assert(APRS_FilterAllows(&s, APRS_PACKET_POSITION));
    s.filter &= (uint16_t)~APRS_FILTER_BIT(APRS_PACKET_POSITION);
    assert(!APRS_FilterAllows(&s, APRS_PACKET_POSITION));
    assert(APRS_FilterAllows(&s, APRS_PACKET_MESSAGE));

    APRS_Frame frame;
    APRS_Sms sms;
    APRS_PacketInfo info;
    char text[APRS_MESSAGE_MAX + 1u];
    memset(text, 'A', APRS_MESSAGE_MAX); text[APRS_MESSAGE_MAX] = 0;
    assert(APRS_BuildSms(&frame, "TA4CCG-6", APRS_PATH_WIDE1_WIDE2, "ta2xyz-3", text, "A12bC"));
    assert(APRS_DecodePacket(&frame, &info) && info.type == APRS_PACKET_MESSAGE);
    assert(!strcmp(info.from, "TA4CCG-6") && !strcmp(info.destination, "APZK5"));
    assert(!APRS_DecodeSms(&frame, "TA2XYZ-2", &sms));
    assert(APRS_DecodeSms(&frame, "TA2XYZ-3", &sms) && sms.type == APRS_SMS_TEXT);
    assert(!strcmp(sms.from, "TA4CCG-6") && !strcmp(sms.id, "A12bC"));
    assert(!strcmp(sms.text, text));
    frame.bytes[20] ^= 1u;
    assert(!APRS_DecodePacket(&frame, &info));
    assert(APRS_BuildAck(&frame, "TA2XYZ-3", APRS_PATH_DIRECT, "TA4CCG-6", "A12bC"));
    assert(APRS_DecodeSms(&frame, "TA4CCG-6", &sms) && sms.type == APRS_SMS_ACK);
    assert(APRS_MatchesReceipt(&sms, "ta2xyz-3", "A12bC"));
    assert(!APRS_MatchesReceipt(&sms, "TA2XYZ-4", "A12bC"));
    assert(!APRS_MatchesReceipt(&sms, "TA2XYZ-3", "A12BC"));
    assert(APRS_BuildSms(&frame, "TA2XYZ-3", APRS_PATH_DIRECT, "TA4CCG-6", "rejA12bC", NULL));
    assert(APRS_DecodeSms(&frame, "TA4CCG-6", &sms) && sms.type == APRS_SMS_REJ);
    assert(APRS_MatchesReceipt(&sms, "TA2XYZ-3", "A12bC"));

    assert(!APRS_BuildBeacon(&frame, &s)); /* no position configured */
    const uint8_t digits[] = {3,7,4,6,5,0,0,3,0,3,1,0,0};
    memcpy(s.position, digits, sizeof(digits));
    s.position_valid = true; s.symbol_table = '/'; s.symbol_code = '[';
    s.path = APRS_PATH_WIDE1_WIDE2; strcpy(s.comment, "GOGUFW");
    assert(APRS_BuildBeacon(&frame, &s));
    assert(APRS_DecodePacket(&frame, &info) && info.type == APRS_PACKET_POSITION);
    const char expected[] = "=3746.50N/03031.00E[GOGUFW";
    assert(info.info_length == strlen(expected));
    assert(!memcmp(frame.bytes + info.info_offset, expected, strlen(expected)));
    /* The shared AX.25 header and FCS must retain all four paths. */
    const uint8_t offsets[] = {16u, 23u, 30u, 23u};
    for (unsigned path = APRS_PATH_DIRECT; path <= APRS_PATH_ARISS; ++path) {
        APRS_Frame message;
        s.path = (APRS_Path)path;
        assert(APRS_BuildBeacon(&frame, &s));
        assert(APRS_DecodePacket(&frame, &info) && info.type == APRS_PACKET_POSITION);
        assert(info.info_offset == offsets[path] && !strcmp(info.from, "TA4CCG-6"));
        assert(APRS_BuildSms(&message, address, s.path, "TA2XYZ-3", "Test", NULL));
        assert(!memcmp(frame.bytes, message.bytes, offsets[path]));
        assert(APRS_DecodePacket(&message, &info) && info.type == APRS_PACKET_MESSAGE);
        assert(info.info_offset == offsets[path]);
    }
    s.path = APRS_PATH_WIDE1_WIDE2;
    s.position[2] = 6;
    assert(!APRS_BuildBeacon(&frame, &s));
    s.position[2] = 4;
    assert(APRS_BuildBeacon(&frame, &s));

    memset(flash, 0xff, sizeof(flash));
    APRS_Log log;
    APRS_LogRecord record;
    const APRS_LogPort port = { NULL, read_flash, program_flash, erase_flash, 0, SIM_SECTORS };
    assert(APRS_LogOpen(&log, &port) && !APRS_LogRead(&log, 0, &record));
    assert(APRS_LogAppend(&log, &frame, 42u, 144800u, -97));
    // The optimized header must remain byte-compatible with the previous firmware.
    const uint8_t header_prefix[]={0x41,0x50,0x4c,0x31,1,0,0,0,42,0,0,0,0xa0,0x35,2,0,0x9f,0xff};
    assert(!memcmp(flash,header_prefix,sizeof(header_prefix)));
    assert(flash[18]==(uint8_t)frame.length&&flash[19]==(uint8_t)(frame.length>>8));
    uint16_t old_crc=0xffff;
    for(unsigned i=4;i<20u+frame.length;i++){
        uint8_t b=i<20?flash[i]:frame.bytes[i-20];
        old_crc^=(uint16_t)b<<8;
        for(unsigned j=0;j<8;j++)old_crc=(uint16_t)((old_crc<<1)^((old_crc&0x8000)?0x1021:0));
    }
    assert(flash[20]==(uint8_t)old_crc&&flash[21]==(uint8_t)(old_crc>>8));
    assert(!memcmp(flash+22,frame.bytes,frame.length));
    assert(APRS_LogRead(&log, 0, &record) && record.sequence == 1u &&
           record.uptime_seconds == 42u && record.rssi_dbm == -97 &&
           record.frequency_khz == 144800u);
    assert(record.frame.length == frame.length && !memcmp(record.frame.bytes, frame.bytes, frame.length));
    /* Torn write must not destroy the previous packet. Reopen and append. */
    fail_program = 1;
    assert(!APRS_LogAppend(&log, &frame, 43u, 144800u, -99));
    fail_program = -1;
    assert(APRS_LogOpen(&log, &port));
    assert(APRS_LogRead(&log, 0, &record) && record.sequence == 1u);
    assert(APRS_LogAppend(&log, &frame, 44u, 144800u, -90));
    assert(APRS_LogRead(&log, 0, &record) && record.sequence == 2u);
    /* Repeated rotation across sector boundaries and recovery after reboot. */
    for (uint32_t i = 3u; i <= 80u; ++i)
        assert(APRS_LogAppend(&log, &frame, i, 144800u, -88));
    assert(APRS_LogOpen(&log, &port));
    assert(APRS_LogRead(&log, 0, &record) && record.sequence == 80u);
    uint32_t last = record.sequence;
    for (uint16_t i = 1u; i < log.slots && APRS_LogRead(&log, i, &record); ++i) {
        assert(record.sequence < last);
        last = record.sequence;
    }
    APRS_Watch watch = {0};
    assert(APRS_WatchStep(&watch, 0, true, true, true, false, false, false) == APRS_WATCH_ENTER);
    assert(APRS_WatchStep(&watch, 100, true, true, false, true, false, false) == APRS_WATCH_HOLD);
    assert(APRS_WatchStep(&watch, 150, true, true, false, true, false, false) == APRS_WATCH_LEAVE);
    assert(APRS_WatchStep(&watch, 200, true, true, true, false, false, false) == APRS_WATCH_ENTER);
    assert(APRS_WatchStep(&watch, 300, true, true, false, true, true, true) == APRS_WATCH_HOLD);
    assert(APRS_WatchStep(&watch, 1000, true, true, false, true, true, true) == APRS_WATCH_HOLD);
    assert(APRS_WatchStep(&watch, 1001, true, false, false, true, true, true) == APRS_WATCH_LEAVE);
    assert(APRS_WatchStep(&watch, 2000, true, true, true, false, false, false) == APRS_WATCH_ENTER);
    assert(APRS_WatchStep(&watch, 6000, true, true, false, true, true, true) == APRS_WATCH_LEAVE);
    assert(APRS_WatchStep(&watch, 6100, false, true, true, true, false, false) == APRS_WATCH_NONE);
    puts("PASS: hidden APRS watch, dwell/hold, forced RF release, PTT preemption");
    puts("PASS: addresses, 67-char SMS, SSID/FCS, ACK peer/ID, profile/filter, beacon, power-cut-safe ring log");
    return 0;
}
