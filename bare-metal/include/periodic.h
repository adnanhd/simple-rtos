#ifndef RTOS_PERIODIC_H
#define RTOS_PERIODIC_H

#include "types.h"

/* A periodic real-time job, released every period ticks and due
 * deadline_us after its release. Its task loops on periodic_wait, the
 * work, periodic_done; any task may take the statistics. Releases are
 * counted from the start of the first job, so they do not drift. */
typedef struct {
    uint32_t jobs;
    uint32_t misses;            /* responses past the deadline */
    uint32_t max_jitter_us;     /* start - release */
    uint32_t max_response_us;   /* done - release */
} PeriodicStats_t;

typedef struct {
    uint32_t period;            /* ticks */
    uint32_t deadline_us;       /* 0: none */
    uint32_t wake;              /* tick of the next release */
    uint32_t releases;
    uint64_t first_us, release_us, start_us;
    PeriodicStats_t stats;
} Periodic_t;

/* The first release is one period after this call */
void periodic_init(Periodic_t *p, uint32_t period_ticks, uint32_t deadline_us);
void periodic_wait(Periodic_t *p);
/* The job the last periodic_wait released is done; a skipped job is not counted */
void periodic_done(Periodic_t *p);
/* Statistics since the last take, then counting starts afresh */
PeriodicStats_t periodic_take(Periodic_t *p);

#endif /* RTOS_PERIODIC_H */
