#include "periodic.h"
#include "scheduler.h"
#include "task.h"
#include "timer.h"
#include "irq.h"

void periodic_init(Periodic_t *p, uint32_t period_ticks, uint32_t deadline_us) {
    p->period = period_ticks;
    p->deadline_us = deadline_us;
    p->wake = scheduler_ticks();
    p->releases = 0;
    p->stats = (PeriodicStats_t){ 0 };
}

void periodic_wait(Periodic_t *p) {
    task_delay_until(&p->wake, p->period);
    p->start_us = timer_now_us();
    if (p->releases == 0)
        p->first_us = p->start_us;
    p->release_us = p->first_us + (uint64_t)p->releases * p->period * timer_tick_us();
    p->releases++;
}

static uint32_t since(uint64_t later, uint64_t earlier) {
    return later > earlier ? (uint32_t)(later - earlier) : 0;
}

void periodic_done(Periodic_t *p) {
    uint32_t jitter = since(p->start_us, p->release_us);
    uint32_t response = since(timer_now_us(), p->release_us);
    uint32_t flags = irq_disable();
    p->stats.jobs++;
    p->stats.misses += p->deadline_us && response > p->deadline_us;
    if (jitter > p->stats.max_jitter_us)
        p->stats.max_jitter_us = jitter;
    if (response > p->stats.max_response_us)
        p->stats.max_response_us = response;
    irq_restore(flags);
}

PeriodicStats_t periodic_take(Periodic_t *p) {
    uint32_t flags = irq_disable();
    PeriodicStats_t s = p->stats;
    p->stats = (PeriodicStats_t){ 0 };
    irq_restore(flags);
    return s;
}
