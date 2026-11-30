#ifndef RTOS_LINK_H
#define RTOS_LINK_H

#include "types.h"

/* Byte link between nodes over the PL011 UART. Received bytes are taken
 * by the interrupt and stamped with the System Timer time. */
void link_init(void);
void link_put(uint8_t byte);
/* Next received byte and its arrival time; false when none is waiting */
bool link_get(uint8_t *byte, uint64_t *time_us);
/* Block until the interrupt has taken new bytes */
void link_wait(void);

#endif /* RTOS_LINK_H */
