#include "event.h"
#include "scheduler.h"
#include "waitq.h"
#include "task.h"
#include "irq.h"

void event_init(Event_t *e) {
    e->set = false;
    e->waiting = NULL;
}

void event_wait(Event_t *e) {
    uint32_t flags = irq_disable();
    if (!e->set)
        waitq_block(&e->waiting);
    irq_restore(flags);
}

void event_set(Event_t *e) {
    uint32_t flags = irq_disable();
    e->set = true;
    while (waitq_wake(&e->waiting))
        ;
    if (scheduler_higher_ready())
        task_yield();
    irq_restore(flags);
}
