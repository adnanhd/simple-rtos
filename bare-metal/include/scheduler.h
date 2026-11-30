#ifndef RTOS_SCHEDULER_H
#define RTOS_SCHEDULER_H

#include "kernel.h"

void scheduler_init(void);
void scheduler_add_task(TCB_t *tcb);
void scheduler_remove_task(TCB_t *tcb);
TCB_t *scheduler_select_next(void);
bool scheduler_higher_ready(void);
void scheduler_preempt(void);
/* Change a task's priority, moving it between ready queues if it is ready */
void scheduler_set_priority(TCB_t *tcb, uint8_t priority);
void scheduler_tick(void);
uint32_t scheduler_ticks(void);
uint32_t scheduler_delay_until(uint32_t *wake, uint32_t period);
TCB_t *scheduler_alloc_task(void);
TCB_t *scheduler_get_task_pool(void);

extern TCB_t *current_tcb;

#endif /* RTOS_SCHEDULER_H */
