#include "mutex.h"
#include "scheduler.h"
#include "waitq.h"
#include "task.h"
#include "irq.h"

void mutex_init(Mutex_t *m) {
    m->owner = NULL;
    m->waiting = NULL;
}

/* The priority the owner must run at: its own or its best waiter's */
static uint8_t inherited(const Mutex_t *m, const TCB_t *owner) {
    uint8_t p = owner->base_priority;
    for (const TCB_t *w = m->waiting; w; w = w->next)
        p = w->priority < p ? w->priority : p;
    return p;
}

void mutex_lock(Mutex_t *m) {
    uint32_t flags = irq_disable();
    if (m->owner == NULL) {
        m->owner = current_tcb;
    } else {
        if (current_tcb->priority < m->owner->priority)
            scheduler_set_priority(m->owner, current_tcb->priority);
        waitq_block(&m->waiting);   /* back here as the owner, handed over by unlock */
    }
    irq_restore(flags);
}

void mutex_unlock(Mutex_t *m) {
    uint32_t flags = irq_disable();
    scheduler_set_priority(m->owner, m->owner->base_priority);
    m->owner = waitq_wake(&m->waiting);
    if (m->owner)
        scheduler_set_priority(m->owner, inherited(m, m->owner));
    if (scheduler_higher_ready())
        task_yield();
    irq_restore(flags);
}
