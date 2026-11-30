#include "semaphore.h"
#include "scheduler.h"
#include "waitq.h"
#include "task.h"
#include "irq.h"

void semaphore_init(Semaphore_t *sem, int init_val) {
    sem->count = init_val;
    sem->waiting = NULL;
}

void semaphore_wait(Semaphore_t *sem) {
    uint32_t flags = irq_disable();
    if (--sem->count < 0)
        waitq_block(&sem->waiting);
    irq_restore(flags);
}

void semaphore_signal(Semaphore_t *sem) {
    uint32_t flags = irq_disable();
    sem->count++;
    if (waitq_wake(&sem->waiting) && scheduler_higher_ready())
        task_yield();
    irq_restore(flags);
}

void semaphore_signal_isr(Semaphore_t *sem) {
    sem->count++;
    waitq_wake(&sem->waiting);
}
