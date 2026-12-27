/* SPDX-License-Identifier: Apache-2.0 */
#ifndef GOGU_APRS_STORE_H
#define GOGU_APRS_STORE_H
#include "aprs_core.h"
#include "aprs_log.h"
enum {APRS_INBOX,APRS_SENT};
enum {APRS_PENDING,APRS_ACKED,APRS_FAILED,APRS_REJECTED,APRS_SENT_NOACK};
#define APRS_INBOX_MAX 32u
#define APRS_SENT_MAX 16u
#define APRS_LOG_LIMIT 64u
void APRS_SetMyCall(const char *call);
typedef struct {
    bool used, unread;
    uint8_t status;
    char peer[10],id[6],text[68];
    uint8_t day_low; /* reuse byte 87, formerly alignment padding */
    uint32_t order;
} APRS_Message;
extern APRS_Settings gAprsSettings;
extern uint8_t gAprsPower,gAprsBeacon; /* LOW1..HIGH, zero-based */
extern bool gAprsGps;
extern uint8_t gAprsCallTone,gAprsCallVol;
bool APRS_StoreInit(void);
bool APRS_StoreProfile(void);
/* CHIRP virtual alias, never an address in the physical NOR journal. */
#define APRS_CHIRP_ALIAS 0xF000u
#define APRS_CHIRP_SIZE 128u
bool APRS_StoreChirpRead(uint8_t *data);
bool APRS_StoreChirpWrite(const uint8_t *data);
bool APRS_StoreSelected(uint8_t k,uint32_t order,uint8_t *index,APRS_Message *m);
bool APRS_StoreGet(uint8_t kind,uint8_t index,APRS_Message *m);
bool APRS_StorePut(uint8_t kind,uint8_t index,const APRS_Message *m);
bool APRS_StoreAdd(uint8_t kind,APRS_Message *m);
uint8_t APRS_StoreCount(uint8_t kind);
uint32_t APRS_StoreTime(uint8_t kind,uint8_t index);
bool APRS_StoreUnread(void);
bool APRS_StoreDuplicate(const APRS_Sms *sms);
bool APRS_StoreReceipt(const APRS_Sms *sms);
uint16_t APRS_StoreNextId(void);
uint32_t LocalStamp(void);
#define APRS_LOG_STAMP (0x80000000u | LocalStamp())
bool APRS_PacketLogAppend(const APRS_Frame *,uint32_t,uint32_t,int16_t);
bool APRS_PacketLogRead(uint8_t,APRS_LogRecord *);
uint32_t APRS_PacketLogTime(const APRS_LogRecord *);
uint32_t APRS_PacketLogHead(void);
uint8_t APRS_PacketLogCount(void);
#endif
