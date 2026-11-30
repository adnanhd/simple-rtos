#include "prop.h"
#include "periodic.h"
#include "scheduler.h"
#include "host_kernel.h"

/* Fake clock: 1 ms ticks; a release starts late_us after it is due, or
 * when the last job ended if that is later */
static uint64_t now_us;
static uint32_t late_us;
uint64_t timer_now_us(void) { return now_us; }
uint32_t timer_tick_us(void) { return 1000; }
void task_delay_until(uint32_t *wake, uint32_t period) {
    *wake += period;
    uint64_t due = (uint64_t)*wake * 1000;
    if (now_us < due)
        now_us = due;
    now_us += late_us;
}

#define PERIOD   10
#define DEADLINE 1000

struct model {
    uint64_t first;
    uint32_t releases;
    PeriodicStats_t stats;
};

/* ops: kind 0 a job, kind 1 a skipped job, kind 2 a take, kind 3 a job;
 * a job starts arg % 4000 us late and works (arg >> 12) % 3000 us. Every
 * take returns what the jobs since the last take add up to: count, misses
 * past the deadline, worst jitter and response from releases counted at
 * whole periods from the first job's start. */
static enum theft_trial_res prop_periodic_stats_add_up(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    struct model m = { 0 };
    Periodic_t p;
    scheduler_init();
    now_us = 0;
    periodic_init(&p, PERIOD, DEADLINE);
    for (size_t k = 0; k < seq->n; k++) {
        uint32_t v = seq->ops[k].arg;
        if (seq->ops[k].kind == 2) {
            PeriodicStats_t s = periodic_take(&p);
            PROP_CHECK(s.jobs == m.stats.jobs && s.misses == m.stats.misses);
            PROP_CHECK(s.max_jitter_us == m.stats.max_jitter_us);
            PROP_CHECK(s.max_response_us == m.stats.max_response_us);
            m.stats = (PeriodicStats_t){ 0 };
            continue;
        }
        late_us = v % 4000;
        periodic_wait(&p);
        uint64_t start = now_us;
        if (m.releases == 0)
            m.first = start;
        uint64_t release = m.first + (uint64_t)m.releases++ * PERIOD * 1000;
        if (seq->ops[k].kind == 1)
            continue;
        now_us += (v >> 12) % 3000;
        periodic_done(&p);
        uint32_t jitter = start > release ? (uint32_t)(start - release) : 0;
        uint32_t response = now_us > release ? (uint32_t)(now_us - release) : 0;
        m.stats.jobs++;
        m.stats.misses += response > DEADLINE;
        m.stats.max_jitter_us = jitter > m.stats.max_jitter_us ? jitter : m.stats.max_jitter_us;
        m.stats.max_response_us = response > m.stats.max_response_us ? response : m.stats.max_response_us;
    }
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape shape = { .len_bits = 7, .kind_bits = 2, .arg_bits = 24 };
    return prop_check("periodic statistics add up to the jobs since the last take",
                      prop_periodic_stats_add_up, &shape, 500);
}
