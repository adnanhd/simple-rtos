#include "irq.h"
#include "timer.h"
#include "scheduler.h"
#include "platform.h"

/* ARM inline assembly IRQ control */
uint32_t irq_disable(void) {
    uint32_t cpsr;
    __asm__ volatile("mrs %0, cpsr" : "=r"(cpsr));
    __asm__ volatile("cpsid i" ::: "memory");
    return cpsr;
}

void irq_restore(uint32_t flags) {
    __asm__ volatile("msr cpsr_c, %0" : : "r"(flags) : "memory");
}

void irq_enable(void) {
    __asm__ volatile("cpsie i" ::: "memory");
}

/* Context switch declared in assembly */
extern void context_switch(uint32_t **old_sp, uint32_t *new_sp);

/* Called from vectors.s IRQ stub */
void irq_dispatch(void) {
    if (timer_irq_pending()) {
        for (uint32_t n = timer_irq_handler(); n > 0; n--)
            scheduler_tick();

        /* If current task was preempted (time slice expired), switch */
        if (current_tcb && current_tcb->state != TASK_STATE_RUNNING) {
            TCB_t *old = current_tcb;
            TCB_t *next = scheduler_select_next();
            if (next != old) {
                context_switch(&old->sp, next->sp);
            }
        }
    }
}
