#ifndef GOGU_APRS_UI_H
#define GOGU_APRS_UI_H
#include "driver/keyboard.h"
void APRS_UI_Open(void);
void APRS_UI_OpenLog(void);
void APRS_UI_OpenSetting(uint8_t item);
int32_t APRS_UI_MenuLoad(uint8_t item);
bool APRS_UI_MenuSave(uint8_t item,int32_t value);
bool APRS_UI_MenuDraw(uint8_t item,char *value,bool editing);
bool APRS_UI_MenuKey(uint8_t item,KEY_Code_t key,bool pressed,bool held);
void APRS_UI_Display(void);
void APRS_UI_DrawPreview(void);
void APRS_UI_Keys(KEY_Code_t key,bool pressed,bool held);
void APRS_UI_Tick(void);
void APRS_UI_Tick500ms(void);
#endif
