#include "timer.h"
#include "platform.h"

/* BCM2835 System Timer: free-running 1 MHz counter, compare channel 1.
 * Channels 0 and 2 belong to the GPU firmware. */
#define ST_BASE     (PERIPHERAL_BASE + 0x3000)
#define ST_CS       (ST_BASE + 0x00)
#define ST_CLO      (ST_BASE + 0x04)
#define ST_CHI      (ST_BASE + 0x08)
#define ST_C1       (ST_BASE + 0x10)
#define ST_CS_M1    (1 << 1)

/* BCM2835 interrupt controller: system timer match 1 is GPU IRQ 1 */
#define IRQ_ENABLE_1    (PERIPHERAL_BASE + 0xB000 + 0x210)

static uint32_t tick_us;
static uint32_t next_match;     /* time of the next tick not yet counted */

/* Count every tick time CLO has passed, then arm C1 at the first one ahead.
 * The compare fires only on CLO == C1, so if CLO passed it before the write
 * landed, arm again; otherwise the timer would stay silent until CLO wraps
 * in 71 minutes. */
static uint32_t count_and_arm(void) {
    uint32_t ticks = 0;
    do {
        while ((int32_t)(mmio_read(ST_CLO) - next_match) >= 0) {
            next_match += tick_us;
            ticks++;
        }
        mmio_write(ST_C1, next_match);
    } while ((int32_t)(mmio_read(ST_CLO) - next_match) >= 0);
    return ticks;
}

void timer_init(uint32_t interval_us) {
    tick_us = interval_us;
    next_match = mmio_read(ST_CLO) + tick_us;
    count_and_arm();
    mmio_write(ST_CS, ST_CS_M1);
    mmio_write(IRQ_ENABLE_1, (1 << 1));
}

bool timer_irq_pending(void) {
    return (mmio_read(ST_CS) & ST_CS_M1) != 0;
}

uint32_t timer_irq_handler(void) {
    mmio_write(ST_CS, ST_CS_M1);
    return count_and_arm();
}

uint32_t timer_tick_us(void) {
    return tick_us;
}

uint64_t timer_now_us(void) {
    uint32_t hi, lo;
    do {
        hi = mmio_read(ST_CHI);
        lo = mmio_read(ST_CLO);
    } while (mmio_read(ST_CHI) != hi);
    return (uint64_t)hi << 32 | lo;
}
