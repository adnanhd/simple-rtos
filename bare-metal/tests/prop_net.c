#include "prop.h"
#include "net.h"
#include "link.h"
#include "mem.h"
#include "scheduler.h"
#include "host_kernel.h"

/* Loopback link: what net_send puts, net_poll gets, each byte stamped
 * with the fake time it was put */
#define WIRE 16384
static uint8_t wire[WIRE];
static uint64_t wire_time[WIRE];
static size_t wire_in, wire_out;
static uint64_t now_us;

void link_init(void) { wire_in = wire_out = 0; }
void link_put(uint8_t byte) { wire_time[wire_in] = now_us; wire[wire_in++] = byte; }
void link_wait(void) { }
bool link_get(uint8_t *byte, uint64_t *time_us) {
    if (wire_out == wire_in)
        return false;
    *byte = wire[wire_out];
    *time_us = wire_time[wire_out++];
    return true;
}
uint64_t timer_now_us(void) { return now_us; }
void task_yield(void) { }

#define SELF 2

static NetMessage_t delivered[128];
static int ndelivered;
static void record(const NetMessage_t *m) { delivered[ndelivered++] = *m; }

/* ops: kind 0 garbage byte arg (never SYNC), kind 1 a frame built from
 * arg. Whatever the stream, the parser yields exactly the frames sent. */
static enum theft_trial_res prop_parser_yields_sent_frames(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    struct frame_parser p = { 0 };
    for (size_t k = 0; k < seq->n; k++) {
        uint32_t v = seq->ops[k].arg;
        if (seq->ops[k].kind == 0) {
            uint8_t byte = (uint8_t)v == FRAME_SYNC ? 0 : (uint8_t)v;
            PROP_CHECK(!frame_feed(&p, byte) && frame_idle(&p));
            continue;
        }
        struct frame f = { .dst = (uint8_t)v, .src = (uint8_t)(v >> 8),
                           .type = (uint8_t)(v >> 16), .len = (uint8_t)(v >> 24) % (FRAME_MAX_PAYLOAD + 1) };
        for (int i = 0; i < f.len; i++)
            f.payload[i] = (uint8_t)(v * 2654435761u >> (i % 24));
        uint8_t bytes[FRAME_MAX_BYTES];
        uint8_t n = frame_encode(&f, bytes);
        int done = 0;
        for (uint8_t i = 0; i < n; i++)
            done += frame_feed(&p, bytes[i]);
        PROP_CHECK(done == 1 && p.frame.dst == f.dst && p.frame.src == f.src);
        PROP_CHECK(p.frame.type == f.type && p.frame.len == f.len);
        for (int i = 0; i < f.len; i++)
            PROP_CHECK(p.frame.payload[i] == f.payload[i]);
    }
    return THEFT_TRIAL_PASS;
}

/* ops: kind 0 a garbage byte arg (never SYNC) put on the wire, kind 1 a
 * frame from arg to this node, to all or to another, of any type and
 * length, sent at time k. What net_send puts on the link, net_poll hands
 * back unchanged: exactly the frames for this node with a type below
 * NET_TYPES, in order, each with the time it was sent. */
static enum theft_trial_res prop_net_delivers_what_was_sent(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    struct frame sent[128];
    uint64_t sent_at[128];
    int nsent = 0;
    init_allocator();
    scheduler_init();
    host_current(1);
    net_init(NULL);
    net_set_address(SELF);
    for (int type = 0; type < NET_TYPES; type++)
        PROP_CHECK(net_subscribe((uint8_t)type, record) == 0);
    ndelivered = 0;
    for (size_t k = 0; k < seq->n; k++) {
        uint32_t v = seq->ops[k].arg;
        now_us = k;
        if (seq->ops[k].kind == 0) {
            wire_time[wire_in] = now_us;
            wire[wire_in++] = (uint8_t)v == FRAME_SYNC ? 0 : (uint8_t)v;
            continue;
        }
        static const uint8_t dsts[3] = { SELF, NET_BROADCAST, SELF + 3 };
        struct frame f;
        net_frame(&f, dsts[v % 3], (uint8_t)(v >> 2), (uint8_t)((v >> 10) % (FRAME_MAX_PAYLOAD + 1)));
        for (int i = 0; i < f.len; i++)
            f.payload[i] = (uint8_t)(v * 2654435761u >> (i % 24));
        net_send(&f);
        if (f.dst != SELF + 3 && f.type < NET_TYPES) {
            sent_at[nsent] = now_us;
            sent[nsent++] = f;
        }
    }
    net_poll();
    PROP_CHECK(ndelivered == nsent);
    for (int i = 0; i < nsent; i++) {
        const struct frame *a = &delivered[i].frame, *b = &sent[i];
        PROP_CHECK(a->dst == b->dst && a->src == SELF && a->type == b->type && a->len == b->len);
        for (int j = 0; j < b->len; j++)
            PROP_CHECK(a->payload[j] == b->payload[j]);
        PROP_CHECK(delivered[i].arrived_us == sent_at[i]);
    }
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape stream = { .len_bits = 7, .kind_bits = 1, .arg_bits = 32 };
    return prop_check("frame parser yields exactly the frames sent",
                      prop_parser_yields_sent_frames, &stream, 500)
         | prop_check("net delivers what was sent, to whom it was sent",
                      prop_net_delivers_what_was_sent, &stream, 500);
}
