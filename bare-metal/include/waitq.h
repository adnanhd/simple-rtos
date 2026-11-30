#ifndef RTOS_WAITQ_H
#define RTOS_WAITQ_H

#include "kernel.h"

/* FIFO of blocked tasks, linked through TCB.next. Callers hold IRQs off. */

/* Block the current task at the tail; returns once a waitq_wake picked it */
void waitq_block(TCB_t **q);

/* Make the oldest waiter ready; returns it, or NULL if none waited */
TCB_t *waitq_wake(TCB_t **q);

#endif /* RTOS_WAITQ_H */
