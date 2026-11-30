#ifndef RTOS_UART_H
#define RTOS_UART_H

#include "types.h"
#include "irq.h"

void uart_init(void);
void uart_putc(char c);
char uart_getc(void);
void uart_puts(const char *s);

/* Receive side for interrupt-driven use: the handler drains the FIFO */
bool uart_rx_ready(void);
uint8_t uart_rx_byte(void);
void uart_rx_irq(irq_handler_t handler);
void uart_rx_irq_mask(bool masked);

#endif /* RTOS_UART_H */
