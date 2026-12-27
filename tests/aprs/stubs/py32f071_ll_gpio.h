#ifndef APRS_HOST_GPIO_H
#define APRS_HOST_GPIO_H
#include <stdint.h>
typedef struct {uint32_t unused;} GPIO_TypeDef;
#define IOPORT_BASE ((uintptr_t)0x50000000u)
#define GPIOA 0x50000000u
#define GPIOB 0x50000400u
#define GPIOC 0x50000800u
#define GPIOF 0x50001400u
#define LL_GPIO_PIN_5 (1u<<5)
#define LL_GPIO_PIN_6 (1u<<6)
#define LL_GPIO_PIN_15 (1u<<15)
#define LL_GPIO_PIN_8 (1u<<8)
#define LL_GPIO_PIN_10 (1u<<10)
#define LL_GPIO_PIN_13 (1u<<13)
static inline void LL_GPIO_SetOutputPin(GPIO_TypeDef*p,uint32_t m){(void)p;(void)m;}
static inline void LL_GPIO_ResetOutputPin(GPIO_TypeDef*p,uint32_t m){(void)p;(void)m;}
static inline void LL_GPIO_TogglePin(GPIO_TypeDef*p,uint32_t m){(void)p;(void)m;}
static inline uint32_t LL_GPIO_IsInputPinSet(GPIO_TypeDef*p,uint32_t m){(void)p;(void)m;return 0;}
static inline uint32_t LL_GPIO_IsOutputPinSet(GPIO_TypeDef*p,uint32_t m){(void)p;(void)m;return 0;}
#endif
