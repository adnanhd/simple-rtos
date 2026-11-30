#include "net.h"
#include "link.h"
#include "mem.h"
#include "mutex.h"
#include "timer.h"
#include "irq.h"

static MQ_t topics[NET_TYPES];
static Mutex_t tx_lock;     /* priority inheritance: a real-time sender
                               does not wait behind middle-priority tasks */
static NetStamp_t stamp_hook;
static uint8_t self;
static struct frame_parser parser;
static NetMessage_t incoming;

void net_init(NetStamp_t stamp) {
    for (int t = 0; t < NET_TYPES; t++)
        mq_init(&topics[t]);
    mutex_init(&tx_lock);
    stamp_hook = stamp;
    self = NET_BROADCAST;
    parser = (struct frame_parser){ 0 };
    link_init();
}

void net_set_address(uint8_t address) {
    self = address;
}

uint8_t net_address(void) {
    return self;
}

/* A subscription is an mq callback that hands the message to its handler */
struct subscription {
    NetHandler_t handler;
};

static void deliver(void *message, void *context) {
    ((struct subscription *)context)->handler(message);
}

int net_subscribe(uint8_t type, NetHandler_t handler) {
    struct subscription *s = type < NET_TYPES ? my_malloc(sizeof *s) : NULL;
    if (!s)
        return -1;
    s->handler = handler;
    return mq_subscribe(&topics[type], deliver, s);
}

void net_send(struct frame *f) {
    uint8_t bytes[FRAME_MAX_BYTES];
    f->src = self;
    mutex_lock(&tx_lock);
    /* No interrupt between the stamp and the SYNC byte leaving */
    uint32_t flags = irq_disable();
    if (stamp_hook)
        stamp_hook(f, timer_now_us());
    uint8_t n = frame_encode(f, bytes);
    link_put(bytes[0]);
    irq_restore(flags);
    for (uint8_t i = 1; i < n; i++)
        link_put(bytes[i]);
    mutex_unlock(&tx_lock);
}

static bool for_me(const struct frame *f) {
    return f->type < NET_TYPES &&
           (self == NET_BROADCAST || f->dst == self || f->dst == NET_BROADCAST);
}

void net_poll(void) {
    uint8_t byte;
    uint64_t time;
    link_wait();
    while (link_get(&byte, &time)) {
        if (frame_idle(&parser) && byte == FRAME_SYNC)
            incoming.arrived_us = time;
        if (frame_feed(&parser, byte) && for_me(&parser.frame)) {
            incoming.frame = parser.frame;
            mq_publish(&topics[incoming.frame.type], &incoming);
        }
    }
}
