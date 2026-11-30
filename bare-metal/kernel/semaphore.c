#include "semaphore.h"
#include "scheduler.h"
#include "irq.h"

/* Weak symbol - overridden by real implementation on bare-metal */
__attribute__((weak)) void task_yield(void) { }

void semaphore_init(Semaphore_t *sem, int init_val) {
    sem->count = init_val;
    sem->waiting = NULL;
}

void semaphore_wait(Semaphore_t *sem) {
    uint32_t flags = irq_disable();
    sem->count--;
    if (sem->count < 0) {
        /* Append so waiters are woken in arrival order */
        TCB_t **tail = &sem->waiting;
        while (*tail)
            tail = &(*tail)->next;
        current_tcb->state = TASK_STATE_BLOCKED;
        current_tcb->next = NULL;
        *tail = current_tcb;
        task_yield();
    }
    irq_restore(flags);
}

/* Count one signal and make the oldest waiter ready; true if one woke */
static bool wake_oldest(Semaphore_t *sem) {
    sem->count++;
    TCB_t *task = sem->waiting;
    if (!task)
        return false;
    sem->waiting = task->next;
    task->next = NULL;
    scheduler_add_task(task);
    return true;
}

void semaphore_signal(Semaphore_t *sem) {
    uint32_t flags = irq_disable();
    if (wake_oldest(sem) && scheduler_higher_ready())
        task_yield();
    irq_restore(flags);
}

void semaphore_signal_isr(Semaphore_t *sem) {
    wake_oldest(sem);
}
