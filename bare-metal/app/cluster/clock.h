#ifndef CLUSTER_CLOCK_H
#define CLUSTER_CLOCK_H

#include "types.h"

/* A node's simulated crystal: local = raw + raw * ppm / 1e6 + offset_us */
struct oscillator {
    int32_t ppm;
    int64_t offset_us;
};

int64_t oscillator_time(const struct oscillator *o, uint64_t raw_us);

#define SYNC_WINDOW 16

/* Maps local time to reference (node 0) time with a line fitted to the
 * last SYNC_WINDOW ping exchanges, each weighted by 1 / half_rtt^2. */
struct clock_sync {
    int64_t x[SYNC_WINDOW];     /* local midpoint of t1 and t4 */
    int64_t y[SYNC_WINDOW];     /* reference midpoint of t2 and t3 */
    double weight[SYNC_WINDOW];
    int count;
    int next;
    int64_t anchor_x;           /* the fitted line passes (anchor_x, anchor_y) */
    int64_t anchor_y;
    double rate;                /* reference us per local us */
};

void clock_sync_init(struct clock_sync *s);
int64_t clock_sync_time(const struct clock_sync *s, int64_t local);

/* Add one exchange: t1 sent and t4 received on this node, t2 received and
 * t3 sent on node 0. Returns the error the old line had at this exchange
 * (reference minus estimate); the true error lies within +/- *half_rtt. */
int64_t clock_sync_add(struct clock_sync *s, int64_t t1, int64_t t2,
                       int64_t t3, int64_t t4, uint32_t *half_rtt);

#endif /* CLUSTER_CLOCK_H */
