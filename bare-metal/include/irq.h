#ifndef RTOS_IRQ_H
#define RTOS_IRQ_H

#include "types.h"

/*
 * On bare-metal ARM these use inline asm (cpsid i / msr cpsr_c).
 * For host unit tests, they are no-ops provided as weak symbols.
 */
uint32_t irq_disable(void);
void irq_restore(uint32_t flags);
void irq_enable(void);

/* Route GPU interrupt irq (0-63) to handler, called from irq_dispatch with
 * IRQs off. A handler may wake tasks; the switch happens on return. */
typedef void (*irq_handler_t)(void);
void irq_attach(unsigned irq, irq_handler_t handler);

#endif /* RTOS_IRQ_H */
