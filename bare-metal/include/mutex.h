#ifndef RTOS_MUTEX_H
#define RTOS_MUTEX_H

#include "kernel.h"

/* Mutex with priority inheritance: while tasks wait for it, the owner runs
 * at the highest of their priorities, so a middle-priority task cannot
 * hold up a high-priority waiter. Waiters get it in arrival order. Not
 * recursive, and a task holds at most one mutex at a time (the raise does
 * not follow chains). */
typedef struct {
    TCB_t *owner;
    TCB_t *waiting;     /* FIFO, linked through TCB.next */
} Mutex_t;

void mutex_init(Mutex_t *m);
void mutex_lock(Mutex_t *m);
void mutex_unlock(Mutex_t *m);

#endif /* RTOS_MUTEX_H */
