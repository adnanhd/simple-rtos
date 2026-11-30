#include "uart.h"
#include "platform.h"
#include "irq.h"

/* PL011 UART register offsets */
#define UART0_BASE      (PERIPHERAL_BASE + 0x201000)

#define UART_DR         (UART0_BASE + 0x00)
#define UART_FR         (UART0_BASE + 0x18)
#define UART_IBRD       (UART0_BASE + 0x24)
#define UART_FBRD       (UART0_BASE + 0x28)
#define UART_LCRH       (UART0_BASE + 0x2C)
#define UART_CR         (UART0_BASE + 0x30)
#define UART_IMSC       (UART0_BASE + 0x38)
#define UART_ICR        (UART0_BASE + 0x44)

/* Flag register bits */
#define UART_FR_TXFF    (1 << 5)
#define UART_FR_RXFE    (1 << 4)
#define UART_IMSC_RX    ((1 << 4) | (1 << 6))   /* RX level and RX timeout */
#define UART_GPU_IRQ    57

#define GPFSEL1         (PERIPHERAL_BASE + 0x200004)

/* VideoCore mailbox, property channel */
#define MBOX_BASE       (PERIPHERAL_BASE + 0xB880)
#define MBOX_READ       (MBOX_BASE + 0x00)
#define MBOX_STATUS     (MBOX_BASE + 0x18)
#define MBOX_WRITE      (MBOX_BASE + 0x20)
#define MBOX_FULL       0x80000000
#define MBOX_EMPTY      0x40000000
#define MBOX_PROP_CH    8
#define MBOX_BUS_ALIAS  0xC0000000  /* uncached GPU view of ARM RAM */

#define UART_CLOCK_HZ   3000000
#define MBOX_POLLS      (1u << 22)

/* Ask the firmware to run the UART clock at UART_CLOCK_HZ; newer firmware
 * defaults to 48 MHz, which breaks the fixed divisors below. */
static void uart_clock_set(void) {
    static volatile uint32_t __attribute__((aligned(16))) msg[9];
    msg[0] = sizeof(msg);
    msg[1] = 0;             /* request */
    msg[2] = 0x00038002;    /* tag: set clock rate */
    msg[3] = 12;
    msg[4] = 0;
    msg[5] = 2;             /* clock id: UART */
    msg[6] = UART_CLOCK_HZ;
    msg[7] = 0;             /* skip turbo */
    msg[8] = 0;             /* end tag */

    uint32_t req = ((uint32_t)msg | MBOX_BUS_ALIAS) | MBOX_PROP_CH;
    /* Give up after MBOX_POLLS reads: a firmware that never answers leaves
     * the clock as it was instead of hanging the boot with no console */
    uint32_t polls = MBOX_POLLS;
    dmb();
    while ((mmio_read(MBOX_STATUS) & MBOX_FULL) && --polls)
        ;
    if (!polls)
        return;
    mmio_write(MBOX_WRITE, req);
    while (--polls) {
        if (!(mmio_read(MBOX_STATUS) & MBOX_EMPTY) &&
            (mmio_read(MBOX_READ) & 0xF) == MBOX_PROP_CH)
            break;
    }
    dmb();
}

void uart_init(void) {
    /* Disable UART */
    mmio_write(UART_CR, 0);

    uart_clock_set();

    /* GPIO14/15 to ALT0 (TXD0/RXD0) */
    uint32_t sel = mmio_read(GPFSEL1);
    sel &= ~((7u << 12) | (7u << 15));
    sel |= (4u << 12) | (4u << 15);
    mmio_write(GPFSEL1, sel);
    dmb();

    /* Clear pending interrupts */
    mmio_write(UART_ICR, 0x7FF);

    /*
     * Set baud rate: 115200 at 3MHz UART clock
     * Divider = 3000000 / (16 * 115200) = 1.627
     * IBRD = 1, FBRD = round(0.627 * 64) = 40
     */
    mmio_write(UART_IBRD, 1);
    mmio_write(UART_FBRD, 40);

    /* 8 data bits, FIFO enabled */
    mmio_write(UART_LCRH, (1 << 4) | (1 << 5) | (1 << 6));

    /* Disable all interrupts */
    mmio_write(UART_IMSC, 0);

    /* Enable UART, TX and RX */
    mmio_write(UART_CR, (1 << 0) | (1 << 8) | (1 << 9));
}

void uart_putc(char c) {
    while (mmio_read(UART_FR) & UART_FR_TXFF)
        ;
    mmio_write(UART_DR, (uint32_t)c);
}

char uart_getc(void) {
    while (mmio_read(UART_FR) & UART_FR_RXFE)
        ;
    return (char)(mmio_read(UART_DR) & 0xFF);
}

void uart_puts(const char *s) {
    while (*s) {
        if (*s == '\n')
            uart_putc('\r');
        uart_putc(*s++);
    }
}

bool uart_rx_ready(void) {
    return !(mmio_read(UART_FR) & UART_FR_RXFE);
}

uint8_t uart_rx_byte(void) {
    return (uint8_t)(mmio_read(UART_DR) & 0xFF);
}

void uart_rx_irq(irq_handler_t handler) {
    mmio_write(UART_ICR, 0x7FF);
    mmio_write(UART_IMSC, UART_IMSC_RX);
    irq_attach(UART_GPU_IRQ, handler);
}

void uart_rx_irq_mask(bool masked) {
    mmio_write(UART_IMSC, masked ? 0 : UART_IMSC_RX);
}
