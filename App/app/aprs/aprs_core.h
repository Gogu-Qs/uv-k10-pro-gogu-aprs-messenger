/* SPDX-License-Identifier: Apache-2.0 */
#ifndef GOGU_APRS_CORE_H
#define GOGU_APRS_CORE_H

#include <stdbool.h>
#include <stdint.h>

#define APRS_ADDRESS_MAX 9u
#define APRS_MESSAGE_MAX 67u
#define APRS_ID_MAX 5u
#define APRS_FRAME_MAX 330u
#define APRS_SAMPLE_RATE 9600u
#define APRS_DEFAULT_FREQUENCY_KHZ 144800u
#define APRS_BEACON_COMMENT_MAX 89u
#define APRS_POSITION_DIGITS 13u

typedef enum {
    APRS_PACKET_OTHER, APRS_PACKET_MESSAGE, APRS_PACKET_POSITION,
    APRS_PACKET_STATUS, APRS_PACKET_WEATHER, APRS_PACKET_TELEMETRY,
    APRS_PACKET_OBJECT, APRS_PACKET_ITEM, APRS_PACKET_QUERY,
    APRS_PACKET_CAPABILITIES, APRS_PACKET_PRIVATE_MESSAGE,
    APRS_PACKET_MICE, APRS_PACKET_NMEA, APRS_PACKET_TYPE_COUNT
} APRS_PacketType;

#define APRS_FILTER_BIT(type) ((uint16_t)1u << (type))
#define APRS_PREVIEW_BIT 0x8000u /* old ON remains ON NO BACKLIGHT */
#define APRS_PREVIEW_LIGHT 0x4000u
#define APRS_FILTER_V2 0x2000u /* old profiles always received private SMS */
#define APRS_FILTER_SCHEMA 0x4133u /* Uses two former padding bytes in v0.2.x profile. */
#define APRS_FILTER_ALL ((uint16_t)((1u << APRS_PACKET_TYPE_COUNT) - 1u))

typedef enum {
    APRS_PATH_DIRECT, APRS_PATH_WIDE1, APRS_PATH_WIDE1_WIDE2, APRS_PATH_ARISS
} APRS_Path;

typedef struct {
    bool enabled, ack, beep;
    uint8_t led;
    char callsign[7]; /* base callsign, separate from the SSID */
    uint8_t ssid;
    uint16_t filter;
    uint8_t path; /* v0.2.3 persistent profile byte */
    char symbol_table, symbol_code;
    bool position_valid; /* user must deliberately save a valid position */
    uint8_t position[APRS_POSITION_DIGITS]; /* DDMMhh DDDMMhh */
    uint8_t hemisphere; /* bit 0: S, bit 1: W */
    char comment[APRS_BEACON_COMMENT_MAX + 1u];
    uint16_t filter_schema; /* offset 122; keeps all old field offsets unchanged */
    uint32_t frequency_khz;
} APRS_Settings;

/* Private text and other messages have independent receive filters.
 * Matched delivery receipts remain protocol control, not Inbox messages. */
void APRS_SettingsDefaults(APRS_Settings *settings);
bool APRS_SettingsAddress(const APRS_Settings *settings,
                          char out[APRS_ADDRESS_MAX + 1u]);
bool APRS_FilterAllows(const APRS_Settings *settings, APRS_PacketType type);

typedef struct {
    uint16_t length;
    uint8_t bytes[APRS_FRAME_MAX]; /* complete AX.25 UI frame, including FCS */
} APRS_Frame;

typedef struct {
    char from[APRS_ADDRESS_MAX + 1u];
    char destination[APRS_ADDRESS_MAX + 1u]; /* AX.25 tocall, not SMS addressee */
    uint16_t info_offset, info_length;
    APRS_PacketType type;
    bool third_party;
} APRS_PacketInfo;

typedef enum {
    APRS_SMS_NONE, APRS_SMS_TEXT, APRS_SMS_ACK, APRS_SMS_REJ
} APRS_SmsType;

typedef struct {
    APRS_SmsType type;
    char from[APRS_ADDRESS_MAX + 1u];
    char id[APRS_ID_MAX + 1u];
    char text[APRS_MESSAGE_MAX + 1u];
} APRS_Sms;

/* Canonical callsign + optional SSID. E.g. "ta4ccg-06" -> "TA4CCG-6".
 * This validates the address syntax, not the operator's authorization. */
bool APRS_NormalizeAddress(const char *input, char out[APRS_ADDRESS_MAX + 1u]);

/* Validate FCS, AX.25 address chain and UI/PID; then classify the info field.
 * The original frame is retained intact, including the digipeater path. */
bool APRS_DecodePacket(const APRS_Frame *frame, APRS_PacketInfo *info);

/* Only messages addressed to own_callsign are returned. Other traffic is
 * still available to the packet log via APRS_DecodePacket(). */
/* Internal fast path: info must come from APRS_DecodePacket(frame);
 * own address must be normalized by APRS_SettingsAddress. */
/* Logical sender and inner information (after an optional third-party wrapper). */
const uint8_t *APRS_DecodeSource(const APRS_Frame *frame,const APRS_PacketInfo *info,char *from);
bool APRS_DecodeSmsInfo(const APRS_Frame *frame,const APRS_PacketInfo *info,const char *ours,APRS_Sms *sms);
bool APRS_DecodeSms(const APRS_Frame *frame, const char *own_callsign,
                    APRS_Sms *sms);

/* A receipt must match both the addressee and exact message ID. */
bool APRS_MatchesReceipt(const APRS_Sms *sms, const char *recipient,
                         const char *id);

/* Build an interoperable APRS addressed message/ACK; no RF transmission. */
bool APRS_BuildSms(APRS_Frame *frame, const char *source, APRS_Path path,
                   const char *to, const char *text, const char *id);
/* Build a messaging-capable uncompressed position beacon using the profile. */
bool APRS_SetGpsPosition(APRS_Settings *s,int32_t lat,int32_t lon);
bool APRS_PositionValid(const APRS_Settings *settings);
bool APRS_BuildBeacon(APRS_Frame *frame, const APRS_Settings *settings);
bool APRS_BuildAck(APRS_Frame *frame, const char *source, APRS_Path path,
                   const char *to, const char *id);

#endif
