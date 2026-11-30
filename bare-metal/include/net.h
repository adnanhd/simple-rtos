#ifndef RTOS_NET_H
#define RTOS_NET_H

/* Addressed, typed messages between nodes, in two layers:
 *   link  frame.h: SYNC dst src type len payload sum; bad frames dropped
 *   net   this file: each node has an address; a received frame for this
 *         node or for all is published to the mq subscribers of its type
 * One task calls net_poll in a loop, and the handlers run in that task.
 * Any task may send. */

#include "frame.h"
#include "mq.h"

#define NET_BROADCAST   0xFF    /* dst of a frame for every node; also the
                                   address of a node not yet given one,
                                   which then takes every frame */
#define NET_TYPES       128     /* message types 0..127 */

/* What a subscriber gets */
typedef struct {
    struct frame frame;
    uint64_t arrived_us;        /* when the link interrupt took its SYNC byte */
} NetMessage_t;

typedef void (*NetHandler_t)(const NetMessage_t *m);

/* Called with IRQs off right before the first byte leaves, to write the
 * time of sending into the frame */
typedef void (*NetStamp_t)(struct frame *f, uint64_t now_us);

void net_init(NetStamp_t stamp);    /* stamp may be NULL */
void net_set_address(uint8_t address);
uint8_t net_address(void);
/* handler gets every later message of this type; -1 if out of memory */
int net_subscribe(uint8_t type, NetHandler_t handler);

/* Send f from this node: the caller sets dst, type, len and payload */
void net_send(struct frame *f);
/* Block until bytes arrive, then deliver every complete frame among them */
void net_poll(void);

static inline void net_frame(struct frame *f, uint8_t dst, uint8_t type, uint8_t len) {
    f->dst = dst;
    f->type = type;
    f->len = len;
}

#endif /* RTOS_NET_H */
