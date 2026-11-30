#include "waitq.h"
#include "scheduler.h"
#include "task.h"

void waitq_block(TCB_t **q) {
    while (*q)
        q = &(*q)->next;
    current_tcb->state = TASK_STATE_BLOCKED;
    current_tcb->next = NULL;
    *q = current_tcb;
    task_yield();
}

TCB_t *waitq_wake(TCB_t **q) {
    TCB_t *task = *q;
    if (task) {
        *q = task->next;
        task->next = NULL;
        scheduler_add_task(task);
    }
    return task;
}
