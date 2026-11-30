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

/* BCM2835 interrupt controller, GPU IRQs 0-63 */
#define IRQ_PENDING_1   (PERIPHERAL_BASE + 0xB204)
#define IRQ_PENDING_2   (PERIPHERAL_BASE + 0xB208)
#define IRQ_ENABLE_1    (PERIPHERAL_BASE + 0xB210)
#define IRQ_ENABLE_2    (PERIPHERAL_BASE + 0xB214)
#define GPU_IRQS        64

static irq_handler_t handlers[GPU_IRQS];

void irq_attach(unsigned irq, irq_handler_t handler) {
    handlers[irq] = handler;
    mmio_write(irq < 32 ? IRQ_ENABLE_1 : IRQ_ENABLE_2, 1u << (irq % 32));
}

static void dispatch_bank(uint32_t pending, unsigned base) {
    while (pending) {
        unsigned bit = (unsigned)__builtin_ctz(pending);
        pending &= pending - 1;
        if (handlers[base + bit])
            handlers[base + bit]();
    }
}

/* Called from vectors.s IRQ stub */
void irq_dispatch(void) {
    if (timer_irq_pending()) {
        for (uint32_t n = timer_irq_handler(); n > 0; n--)
            scheduler_tick();
    }
    dispatch_bank(mmio_read(IRQ_PENDING_1), 0);
    dispatch_bank(mmio_read(IRQ_PENDING_2), 32);

    /* Switch if the tick or a handler preempted the current task */
    scheduler_preempt();
    if (current_tcb && current_tcb->state != TASK_STATE_RUNNING) {
        TCB_t *old = current_tcb;
        TCB_t *next = scheduler_select_next();
        if (next != old)
            context_switch(&old->sp, next->sp);
    }
}
