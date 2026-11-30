#ifndef HOST_KERNEL_H
#define HOST_KERNEL_H

/* Host stand-ins for the kernel around the sync primitives: IRQ masking
 * does nothing, and tasks are pool slots the test runs by hand */

#include "kernel.h"

TCB_t *host_task(uint8_t priority);     /* a dead slot made RUNNING, not current */
TCB_t *host_run(TCB_t *t);              /* t leaves its ready queue and is current */
TCB_t *host_current(uint8_t priority);  /* host_run(host_task(priority)) */

#endif /* HOST_KERNEL_H */
