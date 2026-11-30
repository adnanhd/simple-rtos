/*
 * Cluster node. Every node runs the same image; the router assigns ids.
 *
 * Real-time tasks, highest priority:
 *   clock  pings node 0 every 100 ms and keeps a synchronized clock
 *   sense  samples a sensor at 100 Hz and runs inference, 1 ms deadline
 * Background:
 *   net    runs the message handlers; node 0 also coordinates training
 *   report sends real-time and clock statistics to the router each second
 *   train  federated averaging rounds of a logistic regression model
 *
 * Build with -DLOAD_ABOVE_RT to put training above the real-time tasks.
 */
#include "kernel.h"
#include "scheduler.h"
#include "event.h"
#include "latest.h"
#include "periodic.h"
#include "ipc.h"
#include "mem.h"
#include "timer.h"
#include "kprintf.h"
#include "irq.h"
#include "task.h"
#include "miniuart.h"
#include "proto.h"
#include "clock.h"
#include "model.h"

#ifdef LOAD_ABOVE_RT
enum { PRIO_NET = 1, PRIO_REPORT = 2, PRIO_TRAIN = 3, PRIO_RT = 4 };
#else
enum { PRIO_RT = 0, PRIO_NET = 1, PRIO_REPORT = 2, PRIO_TRAIN = 5 };
#endif

#define TICK_US         1000
#define SENSE_PERIOD    10      /* ticks */
#define DEADLINE_US     1000
#define PING_PERIOD     100     /* ticks */
#define REPORT_PERIOD   1000    /* ticks */
#define ROUND_TIMEOUT   3000    /* ticks; then close the round with the updates in */
#define BATCH           256
#define ROUNDS          40
#define EPOCHS          10
#define LEARNING_RATE   0.05f

static uint8_t node_count;
static struct oscillator crystal;
static Event_t started;
static IPC_t train_queue;

/* The weights inference and training start from */
struct model_state {
    uint16_t round;
    float w[NWEIGHT];
};
static struct model_state model_store;
static Latest_t model;

/* This node's line from local to node 0 time */
static struct clock_sync sync_store;
static Latest_t sync;

/* sense fills one batch while train reads the other */
static struct sample batches[2][BATCH];
static volatile int ready_batch = -1;
static volatile bool training;
static volatile uint32_t last_train_us;

static Periodic_t sense_job;
static struct {
    uint32_t correct, total;    /* alarms that matched the true fault state */
    uint32_t exchanges, max_error, max_half_rtt;
} counters;

static bool is_coordinator(void) {
    return net_address() == 0;
}

/* Fill the fields that must hold the moment of sending; IRQs are off */
static void stamp(struct frame *f, uint64_t raw) {
    int64_t local = oscillator_time(&crystal, raw);
    if (f->type == MSG_PING) {
        put_u64(f, PING_T1, (uint64_t)local);
    } else if (f->type == MSG_PONG) {
        put_u64(f, PONG_T3, (uint64_t)local);
    } else if (f->type == MSG_STATS) {
        static struct clock_sync line;
        latest_get(&sync, &line);
        put_u64(f, STATS_RAW, raw);
        put_u64(f, STATS_SYNCED,
                (uint64_t)(is_coordinator() ? local : clock_sync_time(&line, local)));
    }
}

/* ---- node 0: federated averaging coordinator ---- */

static struct {
    bool active;
    uint16_t round;
    uint32_t began;         /* tick the round's weights went out */
    uint8_t expected;       /* nodes still answering */
    uint8_t got;
    uint32_t answered[8];   /* bit per node id: its update is counted */
    uint32_t samples, correct;
    float brier;
    float w[NWEIGHT], dw_sum[NWEIGHT];
} coord;

static void coord_begin(uint16_t round) {
    struct frame f;
    coord.active = round < ROUNDS;
    coord.round = round;
    coord.began = scheduler_ticks();
    coord.got = 0;
    for (int k = 0; k < 8; k++)
        coord.answered[k] = 0;
    coord.samples = coord.correct = 0;
    coord.brier = 0;
    net_frame(&f, NODE_ALL, MSG_WEIGHTS, 3 + 4 * NWEIGHT);
    uint8_t at = put_u16(&f, 0, round);
    at = put_u8(&f, at, round < ROUNDS);
    for (int j = 0; j < NWEIGHT; j++) {
        at = put_f32(&f, at, coord.w[j]);
        coord.dw_sum[j] = 0;
    }
    net_send(&f);
}

static void coord_finish(void) {
    struct frame f;
    for (int j = 0; j < NWEIGHT; j++)
        coord.w[j] += coord.dw_sum[j] / (float)coord.samples;
    net_frame(&f, NODE_ROUTER, MSG_ROUND, 11);
    uint8_t at = put_u16(&f, 0, coord.round);
    at = put_f32(&f, at, coord.brier / (float)coord.samples);
    at = put_f32(&f, at, (float)coord.correct / (float)coord.samples);
    put_u8(&f, at, coord.got);
    net_send(&f);
    coord_begin(coord.round + 1);
}

/* A lost frame or a dead node must not stall training: after
 * ROUND_TIMEOUT close the round with the updates that came and expect only
 * those nodes from then on, or send the weights again if none came */
static void coord_check_timeout(void) {
    if (!coord.active || scheduler_ticks() - coord.began < ROUND_TIMEOUT)
        return;
    if (coord.got > 0) {
        coord.expected = coord.got;     /* stop waiting for the silent ones */
        coord_finish();
    } else {
        coord_begin(coord.round);
    }
}

static void on_update(const NetMessage_t *m) {
    const struct frame *f = &m->frame;
    if (!is_coordinator() || !coord.active || get_u16(f, 0) != coord.round)
        return;
    uint32_t bit = 1u << (f->src % 32);
    if (coord.answered[f->src / 32] & bit)
        return;     /* a node that trained twice on resent weights */
    coord.answered[f->src / 32] |= bit;
    uint16_t samples = get_u16(f, 22);
    for (int j = 0; j < NWEIGHT; j++)
        coord.dw_sum[j] += get_f32(f, 2 + 4 * j) * samples;
    coord.samples += samples;
    coord.brier += get_f32(f, 24);
    coord.correct += get_u16(f, 28);
    if (++coord.got >= coord.expected)
        coord_finish();
}

/* ---- message handlers, run by the net task ---- */

static void on_assign(const NetMessage_t *m) {
    const struct frame *f = &m->frame;
    net_set_address(f->payload[0]);
    node_count = f->payload[1];
    crystal.ppm = (int32_t)get_u32(f, 2);
    crystal.offset_us = (int64_t)get_u64(f, 6);
    kprintf("node %u of %u, crystal %d ppm, offset %d ms\n", net_address(), node_count,
            crystal.ppm, (int32_t)(crystal.offset_us / 1000));
}

static void on_start(const NetMessage_t *m) {
    (void)m;
    coord.expected = node_count;
    event_set(&started);
    if (is_coordinator())
        coord_begin(0);
}

static void on_ping(const NetMessage_t *m) {
    struct frame reply;
    net_frame(&reply, m->frame.src, MSG_PONG, 26);
    put_u16(&reply, 0, get_u16(&m->frame, 0));
    put_u64(&reply, 2, get_u64(&m->frame, PING_T1));
    put_u64(&reply, 10, (uint64_t)oscillator_time(&crystal, m->arrived_us));
    net_send(&reply);
}

static void on_pong(const NetMessage_t *m) {
    static struct clock_sync line;
    uint32_t half_rtt;
    latest_get(&sync, &line);
    int64_t error = clock_sync_add(&line, (int64_t)get_u64(&m->frame, 2),
                                   (int64_t)get_u64(&m->frame, 10),
                                   (int64_t)get_u64(&m->frame, 18),
                                   oscillator_time(&crystal, m->arrived_us), &half_rtt);
    latest_put(&sync, &line);
    uint32_t magnitude = (uint32_t)(error < 0 ? -error : error);
    counters.exchanges++;
    counters.max_error = magnitude > counters.max_error ? magnitude : counters.max_error;
    counters.max_half_rtt = half_rtt > counters.max_half_rtt ? half_rtt : counters.max_half_rtt;
}

static void on_weights(const NetMessage_t *m) {
    struct model_state s = { .round = get_u16(&m->frame, 0) };
    for (int j = 0; j < NWEIGHT; j++)
        s.w[j] = get_f32(&m->frame, 3 + 4 * j);
    latest_put(&model, &s);
    if (m->frame.payload[2])
        ipc_send(&train_queue, (void *)(uintptr_t)s.round);
}

static void net_task(void) {
    struct frame hello;
    net_frame(&hello, NODE_ROUTER, MSG_HELLO, 0);
    net_send(&hello);
    while (1) {
        net_poll();
        /* node 0 hears pings from every live node each 100 ms */
        if (is_coordinator())
            coord_check_timeout();
    }
}

/* ---- real-time tasks ---- */

static void clock_task(void) {
    Periodic_t ping;
    event_wait(&started);
    if (is_coordinator())
        return;
    periodic_init(&ping, PING_PERIOD, 0);
    for (uint16_t seq = 0;; seq++) {
        periodic_wait(&ping);
        struct frame f;
        net_frame(&f, 0, MSG_PING, 10);
        put_u16(&f, 0, seq);
        net_send(&f);
    }
}

static void sense_task(void) {
    static struct sensor sensor;
    int fill = 0;
    uint16_t n = 0;
    event_wait(&started);
    sensor_init(&sensor, net_address());
    periodic_init(&sense_job, SENSE_PERIOD, DEADLINE_US);
    while (1) {
        periodic_wait(&sense_job);
        sensor_read(&sensor);
        if (sensor.k < WINDOW)
            continue;
        struct sample *out = &batches[fill][n];
        struct model_state now;
        features(&sensor, out->x);
        out->y = sensor.fault;
        latest_get(&model, &now);
        bool alarm = predict(now.w, out->x) > 0.5f;
        if (++n == BATCH) {
            n = 0;
            if (!training) {
                ready_batch = fill;
                fill ^= 1;
            }
        }
        periodic_done(&sense_job);
        counters.correct += alarm == sensor.fault;
        counters.total++;
    }
}

/* ---- background ---- */

static void train_task(void) {
    while (1) {
        void *msg;
        ipc_receive(&train_queue, &msg);
        uint16_t round = (uint16_t)(uintptr_t)msg;
        while (ready_batch < 0)
            task_sleep(10);
        training = true;
        const struct sample *data = batches[ready_batch];
        struct model_state from;
        float dw[NWEIGHT], brier;
        uint16_t correct;
        latest_get(&model, &from);
        uint64_t t0 = timer_now_us();
        evaluate(from.w, data, BATCH, &brier, &correct);
        train_local(from.w, data, BATCH, EPOCHS, LEARNING_RATE, dw);
        last_train_us = (uint32_t)(timer_now_us() - t0);
        training = false;

        struct frame f;
        net_frame(&f, 0, MSG_UPDATE, 30);
        uint8_t at = put_u16(&f, 0, round);
        for (int j = 0; j < NWEIGHT; j++)
            at = put_f32(&f, at, dw[j]);
        at = put_u16(&f, at, BATCH);
        at = put_f32(&f, at, brier);
        put_u16(&f, at, correct);
        net_send(&f);
    }
}

static void report_task(void) {
    Periodic_t second;
    event_wait(&started);
    periodic_init(&second, REPORT_PERIOD, 0);
    while (1) {
        periodic_wait(&second);
        PeriodicStats_t rt = periodic_take(&sense_job);
        struct model_state now;
        latest_get(&model, &now);
        uint32_t flags = irq_disable();
        uint32_t fields[11] = {
            rt.jobs, rt.misses, rt.max_jitter_us, rt.max_response_us,
            counters.correct, counters.total, last_train_us, now.round,
            counters.exchanges, counters.max_error, counters.max_half_rtt,
        };
        counters.correct = counters.total = 0;
        counters.exchanges = counters.max_error = counters.max_half_rtt = 0;
        irq_restore(flags);

        struct frame f;
        net_frame(&f, NODE_ROUTER, MSG_STATS, 60);
        uint8_t at = 0;
        for (int i = 0; i < 11; i++)
            at = put_u32(&f, at, fields[i]);
        net_send(&f);
    }
}

void kernel_main(void) {
    miniuart_init();
    kprintf_init(miniuart_putc);
    init_allocator();
    scheduler_init();
    net_init(stamp);
    event_init(&started);
    ipc_init(&train_queue, 4);
    clock_sync_init(&sync_store);
    latest_init(&sync, &sync_store, sizeof sync_store);
    latest_init(&model, &model_store, sizeof model_store);
    net_subscribe(MSG_ASSIGN, on_assign);
    net_subscribe(MSG_START, on_start);
    net_subscribe(MSG_PING, on_ping);
    net_subscribe(MSG_PONG, on_pong);
    net_subscribe(MSG_WEIGHTS, on_weights);
    net_subscribe(MSG_UPDATE, on_update);
    kprintf("\n=== RTOS cluster node ===\n");

    task_create(net_task, PRIO_NET);
    task_create(clock_task, PRIO_RT);
    task_create(sense_task, PRIO_RT);
    task_create(report_task, PRIO_REPORT);
    task_create(train_task, PRIO_TRAIN);
    kernel_start(TICK_US);
}
