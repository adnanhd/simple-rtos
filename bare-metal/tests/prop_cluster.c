#include "prop.h"
#include "clock.h"

/* The bound a node reports: at each exchange the old estimate's true error
 * is within |returned error| + half_rtt, for any crystal error (+/-500 ppm,
 * +/-1 s) and any delays (each way 0..4 ms, master hold 0..2 ms). The
 * first op's arg sets the crystal; each later op is one exchange. */
static enum theft_trial_res prop_sync_error_within_reported_bound(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    if (seq->n == 0)
        return THEFT_TRIAL_SKIP;
    uint32_t c = seq->ops[0].arg;
    struct oscillator node = { .ppm = (int32_t)(c % 1001) - 500,
                               .offset_us = (int64_t)(c / 1001 % 2000001) - 1000000 };
    struct clock_sync s;
    clock_sync_init(&s);
    uint64_t raw = 1000000;
    for (size_t k = 1; k < seq->n; k++) {
        uint32_t v = seq->ops[k].arg;
        uint64_t up = v % 4001, hold = v / 4001 % 2001, down = v / 8006001 % 4001;
        raw += 100000;
        int64_t t1 = oscillator_time(&node, raw);
        int64_t t2 = (int64_t)(raw + up), t3 = t2 + (int64_t)hold;
        int64_t t4 = oscillator_time(&node, raw + up + hold + down);
        int64_t x = t1 + (t4 - t1) / 2;
        int64_t truth_at_x = (int64_t)raw + (int64_t)(up + hold + down) / 2;
        int64_t estimate = clock_sync_time(&s, x);
        uint32_t half_rtt;
        int64_t reported = clock_sync_add(&s, t1, t2, t3, t4, &half_rtt);
        if (k == 1)
            continue;   /* the first exchange only acquires the offset */
        int64_t true_error = estimate - truth_at_x;
        /* slack: the node measures the RTT on its own crystal, off by up
         * to 500 ppm of 10 ms, plus integer rounding */
        int64_t bound = (reported < 0 ? -reported : reported) + half_rtt + 5;
        PROP_CHECK(true_error <= bound && -true_error <= bound);
    }
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape exchanges = { .len_bits = 6, .kind_bits = 1, .arg_bits = 32 };
    return prop_check("clock error stays within the reported bound",
                      prop_sync_error_within_reported_bound, &exchanges, 500);
}
