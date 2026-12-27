/* K10 PA4/TIM14 Bell 202 receiver. Called only by the GOGU watch. */
#pragma once
#include "aprs/aprs_core.h"
extern bool gAprsRxActive;
extern uint8_t gAprsRxStarts;
void APRS_RxStart(void);
void APRS_RxStop(void);
bool APRS_K10Frame(APRS_Frame *frame);
bool APRS_IsBusy(void);
void APRS_OnRadioRetune(void);
bool APRS_AdcYield(void);
void APRS_AdcResume(void);
void ACTION_Aprs(void);
