/* HOST TEST declarations only: not an implementation of the radio store or RF service. */
#ifndef APRS_VIEW_TEST_SERVICE_H
#define APRS_VIEW_TEST_SERVICE_H
#include "app/aprs/aprs_log.h"
extern APRS_Settings gAprsSettings;
extern uint8_t gAprsPower,gAprsBeacon; extern bool gAprsGps;
enum {APRS_INBOX,APRS_SENT,APRS_DRAFTS};
enum {APRS_PENDING,APRS_ACKED,APRS_FAILED,APRS_REJECTED,APRS_SENT_NOACK};
typedef struct {bool used,unread;uint8_t status;uint32_t order;char peer[10],id[6],text[68];} APRS_Message;
bool APRS_ServiceEnabled(void);
bool APRS_ServiceSend(const char *,const char *);
void APRS_ServiceDrawSendNotice(bool);
void APRS_ServiceRefreshUnread(void);
bool APRS_StorePut(uint8_t,uint8_t,const APRS_Message*);
bool APRS_StoreSelected(uint8_t k,uint32_t order,uint8_t *index,APRS_Message *m);
bool APRS_StoreGet(uint8_t,uint8_t,APRS_Message*);
uint8_t APRS_StoreCount(uint8_t);
uint16_t APRS_StoreTime(uint8_t,uint8_t);
bool APRS_StoreProfile(void);
bool APRS_PacketLogRead(uint8_t,APRS_LogRecord*);
uint32_t APRS_PacketLogHead(void);
uint8_t APRS_PacketLogCount(void);
uint16_t APRS_PacketLogTime(const APRS_LogRecord*);
#endif
