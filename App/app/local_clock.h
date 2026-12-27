#pragma once
#include <stdint.h>
/* One-based minute of day. Zero is reserved for unsynchronised records. */
uint16_t LocalMinute(void);
uint32_t LocalStamp(void);
void FormatDay(char *out,uint16_t day);
static inline void FormatMinute(char *s, uint16_t stamp)
{
    unsigned m = stamp - 1u;
    if (m < 1440u) snprintf(s,6,"%02u:%02u",m/60,m%60);
    else strcpy(s,"--:--");
}
