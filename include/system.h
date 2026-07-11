#ifndef SYSTEM_H
#define SYSTEM_H
#include <stdint.h>

#define SYSCLK_HZ 72000000UL
#define APB1_HZ   36000000UL

void     system_clock_init(void);
void     systick_init(void);
uint32_t millis(void);
void     delay_ms(uint32_t ms);

#endif
