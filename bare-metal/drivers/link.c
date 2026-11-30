#include "link.h"
#include "uart.h"
#include "semaphore.h"
#include "timer.h"
#include "irq.h"

/* Link over the PL011: its 16-byte FIFO takes a whole small frame per QEMU
 * main-loop pass, where the mini UART takes one byte */

/* Received bytes with the System Timer time the interrupt took them.
 * When the ring is full the interrupt stops taking bytes and masks itself;
 * they wait in the UART FIFO (in QEMU the sender then waits on TCP) until
 * the reader has freed half the ring, so no byte is dropped here. */
#ifndef RX_RING
#define RX_RING 256     /* -DRX_RING=32 makes the pause easy to reach */
#endif
static struct {
    uint64_t time_us;
    uint8_t byte;
} ring[RX_RING];
static volatile uint32_t ring_head, ring_tail;
static volatile bool paused;
static Semaphore_t rx_ready;

static uint32_t ring_used(void) {
    return (ring_head - ring_tail + RX_RING) % RX_RING;
}

static void link_isr(void) {
    bool got = false;
    while (uart_rx_ready()) {
        uint32_t next = (ring_head + 1) % RX_RING;
        if (next == ring_tail) {
            uart_rx_irq_mask(true);
            paused = true;
            break;
        }
        ring[ring_head].time_us = timer_now_us();
        ring[ring_head].byte = uart_rx_byte();
        ring_head = next;
        got = true;
    }
    if (got)
        semaphore_signal_isr(&rx_ready);
}

void link_init(void) {
    semaphore_init(&rx_ready, 0);
    uart_init();
    uart_rx_irq(link_isr);
}

void link_put(uint8_t byte) {
    uart_putc((char)byte);
}

bool link_get(uint8_t *byte, uint64_t *time_us) {
    if (ring_tail == ring_head)
        return false;
    *byte = ring[ring_tail].byte;
    *time_us = ring[ring_tail].time_us;
    ring_tail = (ring_tail + 1) % RX_RING;
    uint32_t flags = irq_disable();
    if (paused && ring_used() < RX_RING / 2) {
        paused = false;
        uart_rx_irq_mask(false);
    }
    irq_restore(flags);
    return true;
}

void link_wait(void) {
    semaphore_wait(&rx_ready);
}
