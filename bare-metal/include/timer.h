#ifndef RTOS_TIMER_H
#define RTOS_TIMER_H

#include "types.h"

void timer_init(uint32_t interval_us);
bool timer_irq_pending(void);
/* Acknowledge the tick; returns the ticks elapsed: more than 1 if late,
 * 0 for a match already counted */
uint32_t timer_irq_handler(void);
/* Free-running 1 MHz System Timer, microseconds since power-on */
uint64_t timer_now_us(void);
/* The tick length given to timer_init */
uint32_t timer_tick_us(void);

#endif /* RTOS_TIMER_H */
