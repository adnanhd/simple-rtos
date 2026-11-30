#include "host_kernel.h"
#include "scheduler.h"
#include "irq.h"

uint32_t irq_disable(void) { return 0; }
void irq_restore(uint32_t flags) { (void)flags; }

TCB_t *host_task(uint8_t priority) {
    TCB_t *pool = scheduler_get_task_pool();
    for (int i = 0; i < MAX_TASKS; i++) {
        if (pool[i].state == TASK_STATE_DEAD) {
            pool[i].priority = pool[i].base_priority = priority;
            pool[i].state = TASK_STATE_RUNNING;
            pool[i].next = NULL;
            return &pool[i];
        }
    }
    return NULL;
}

TCB_t *host_run(TCB_t *t) {
    if (t->state == TASK_STATE_READY)
        scheduler_remove_task(t);
    t->state = TASK_STATE_RUNNING;
    current_tcb = t;
    return t;
}

TCB_t *host_current(uint8_t priority) {
    return host_run(host_task(priority));
}
