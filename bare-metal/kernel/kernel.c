#include "kernel.h"
#include "scheduler.h"
#include "uart.h"
#include "timer.h"
#include "mem.h"
#include "kprintf.h"
#include "irq.h"
#include "task.h"

extern void context_switch(uint32_t **old_sp, uint32_t *new_sp);
extern void task_initial_entry(void);

static void task_init_stack(TCB_t *tcb, TaskFunction_t func) {
    uint32_t *sp = tcb->stack_base + (TASK_STACK_SIZE / sizeof(uint32_t));

    /* Build a fake context frame matching context_switch's layout:
     * push {cpsr}, push {r0-r12, lr} */
    *(--sp) = 0x00000153;                    /* cpsr: SVC mode, IRQs enabled */
    *(--sp) = (uint32_t)task_initial_entry;  /* lr */
    *(--sp) = 0;                             /* r12 */
    *(--sp) = 0;                             /* r11 */
    *(--sp) = 0;                             /* r10 */
    *(--sp) = 0;                             /* r9 */
    *(--sp) = 0;                             /* r8 */
    *(--sp) = 0;                             /* r7 */
    *(--sp) = 0;                             /* r6 */
    *(--sp) = 0;                             /* r5 */
    *(--sp) = (uint32_t)func;               /* r4 = task function pointer */
    *(--sp) = 0;                             /* r3 */
    *(--sp) = 0;                             /* r2 */
    *(--sp) = 0;                             /* r1 */
    *(--sp) = 0;                             /* r0 */

    tcb->sp = sp;
}

int task_create(TaskFunction_t func, uint8_t priority) {
    if (priority >= MAX_PRIORITIES)
        return -1;

    TCB_t *tcb = scheduler_alloc_task();
    if (!tcb)
        return -1;

    tcb->priority = priority;
    tcb->base_priority = priority;
    tcb->delay_ticks = 0;
    tcb->message = NULL;

    /* Free the stack left by a dead task that used this TCB, then allocate */
    my_free(tcb->stack_base);
    tcb->stack_base = (uint32_t *)my_malloc(TASK_STACK_SIZE);
    if (!tcb->stack_base) {
        tcb->state = TASK_STATE_DEAD;
        return -1;
    }

    task_init_stack(tcb, func);
    scheduler_add_task(tcb);
    return (int)tcb->task_id;
}

void task_yield(void) {
    uint32_t flags = irq_disable();
    TCB_t *old = current_tcb;
    if (old->state == TASK_STATE_RUNNING) {
        old->state = TASK_STATE_READY;
        scheduler_add_task(old);
    }
    TCB_t *next = scheduler_select_next();
    /* Switch with IRQs off; the resumed task restores its own CPSR */
    if (next != old)
        context_switch(&old->sp, next->sp);
    irq_restore(flags);
}

void task_sleep(uint32_t ticks) {
    uint32_t flags = irq_disable();
    current_tcb->state = TASK_STATE_SLEEPING;
    current_tcb->delay_ticks = ticks;
    task_yield();
    irq_restore(flags);
}

void task_delay_until(uint32_t *wake, uint32_t period) {
    uint32_t flags = irq_disable();
    uint32_t ticks = scheduler_delay_until(wake, period);
    if (ticks) {
        current_tcb->state = TASK_STATE_SLEEPING;
        current_tcb->delay_ticks = ticks;
        task_yield();
    }
    irq_restore(flags);
}

void task_exit(void) {
    uint32_t flags = irq_disable();
    current_tcb->state = TASK_STATE_DEAD;
    task_yield();
    /* Reached only if nothing else was ready; the next tick switches away */
    irq_restore(flags);
    while (1) ;
}

static void idle_task(void) {
    while (1)
        __asm__ volatile("wfi");
}

void kernel_start(uint32_t tick_us) {
    /* Something is always ready, so a task that blocks always switches away */
    if (task_create(idle_task, IDLE_PRIORITY) < 0) {
        kprintf("ERROR: no room for the idle task\n");
        while (1)
            __asm__ volatile("wfi");
    }
    TCB_t *first = scheduler_select_next();
    timer_init(tick_us);
    /* Load the first task's frame; its CPSR turns IRQs on */
    __asm__ volatile(
        "mov sp, %0\n"
        "pop {r0-r12, lr}\n"
        "pop {r2}\n"
        "msr cpsr_c, r2\n"
        "bx lr\n"
        :
        : "r"(first->sp)
        : "memory");
    __builtin_unreachable();
}
