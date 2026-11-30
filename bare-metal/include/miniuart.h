#ifndef RTOS_MINIUART_H
#define RTOS_MINIUART_H

#include "types.h"

/* Console on the mini UART, for when the PL011 carries something else */
void miniuart_init(void);
void miniuart_putc(char c);

#endif /* RTOS_MINIUART_H */
