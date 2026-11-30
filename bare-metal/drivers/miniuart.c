#include "miniuart.h"
#include "platform.h"

/* BCM2835 mini UART (AUX), transmit only; QEMU maps it to the second -serial */
#define AUX_BASE        (PERIPHERAL_BASE + 0x215000)
#define AUX_ENABLES     (AUX_BASE + 0x04)
#define AUX_MU_IO       (AUX_BASE + 0x40)
#define AUX_MU_IER      (AUX_BASE + 0x44)
#define AUX_MU_LCR      (AUX_BASE + 0x4C)
#define AUX_MU_LSR      (AUX_BASE + 0x54)
#define AUX_MU_CNTL     (AUX_BASE + 0x60)
#define AUX_MU_BAUD     (AUX_BASE + 0x68)
#define LSR_TX_EMPTY    (1 << 5)

void miniuart_init(void) {
    mmio_write(AUX_ENABLES, mmio_read(AUX_ENABLES) | 1);
    mmio_write(AUX_MU_CNTL, 0);
    mmio_write(AUX_MU_IER, 0);
    mmio_write(AUX_MU_LCR, 3);          /* 8 data bits */
    mmio_write(AUX_MU_BAUD, 270);       /* 115200 at a 250 MHz core clock */
    mmio_write(AUX_MU_CNTL, 2);         /* TX on */
}

void miniuart_putc(char c) {
    while (!(mmio_read(AUX_MU_LSR) & LSR_TX_EMPTY))
        ;
    mmio_write(AUX_MU_IO, (uint32_t)c);
}
