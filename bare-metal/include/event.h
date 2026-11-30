#ifndef RTOS_EVENT_H
#define RTOS_EVENT_H

#include "kernel.h"

/* A flag that stays set: event_set releases every waiter at once, and any
 * later event_wait returns at once. For "has X happened yet". */
typedef struct {
    bool set;
    TCB_t *waiting;     /* FIFO, linked through TCB.next */
} Event_t;

void event_init(Event_t *e);
void event_set(Event_t *e);
void event_wait(Event_t *e);

#endif /* RTOS_EVENT_H */
