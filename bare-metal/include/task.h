#ifndef RTOS_TASK_H
#define RTOS_TASK_H

#include "kernel.h"

/* Task API for applications */
int task_create(TaskFunction_t func, uint8_t priority);
void task_yield(void);
void task_sleep(uint32_t ticks);
void task_exit(void);

/* Add the idle task, then run the highest-priority task with a timer tick
 * every tick_us; never returns */
void kernel_start(uint32_t tick_us);

#endif /* RTOS_TASK_H */
