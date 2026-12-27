#include "app/calltx_store.h"
#ifdef ENABLE_GOGUFW_APRS_CORE
#include "app/aprs/aprs_store.h"
#else
#include "app/messenger_store.h"
#endif

uint8_t gCallTxTone;
uint8_t gCallTxVol;

void CALLTX_STORE_Init(void)
{
#ifdef ENABLE_GOGUFW_APRS_CORE
    APRS_StoreInit();gCallTxTone=gAprsCallTone;gCallTxVol=gAprsCallVol;
#else
    MSG_STORE_GetCallTx(&gCallTxTone, &gCallTxVol);
#endif
}

void CALLTX_STORE_Save(void)
{
#ifdef ENABLE_GOGUFW_APRS_CORE
    gAprsCallTone=gCallTxTone;gAprsCallVol=gCallTxVol;APRS_StoreProfile();
#else
    MSG_STORE_SetCallTx(gCallTxTone, gCallTxVol);
#endif
}
