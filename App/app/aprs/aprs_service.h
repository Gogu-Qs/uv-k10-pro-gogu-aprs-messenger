#ifndef GOGU_APRS_SERVICE_H
#define GOGU_APRS_SERVICE_H
#include "aprs_store.h"
bool APRS_ServiceEnabled(void);
bool APRS_ServiceOwnsRadio(void);
void APRS_ServiceRelease(void);
void APRS_ServiceTick(void);
bool APRS_ServicePowerSaveWindow(void);

bool APRS_ServiceUnread(void);
void APRS_ServiceRefreshUnread(void);
bool APRS_ServiceSend(const char *to,const char *text);
bool APRS_ServiceBeacon(void);
void APRS_ServiceGpsNotice(bool enabled);
void APRS_ServiceDrawSendNotice(bool main_screen);
extern bool gAprsOverlayActive;
void APRS_ServiceOverlayBegin(void);
void APRS_ServiceOverlayEnd(void);
void APRS_ServiceCancelPreview(void);
void APRS_ServiceTuneOverlay(void);
#endif
