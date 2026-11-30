#ifndef RTOS_FRAME_H
#define RTOS_FRAME_H

#include "types.h"

/* Wire format, the link layer of net.h:
 *   SYNC dst src type len payload[len] sum
 * sum is the low byte of dst + src + type + len + payload. Multi-byte
 * payload fields are little-endian; floats are IEEE-754 single. */
#define FRAME_SYNC          0x7E
#define FRAME_MAX_PAYLOAD   64

struct frame {
    uint8_t dst;
    uint8_t src;
    uint8_t type;
    uint8_t len;
    uint8_t payload[FRAME_MAX_PAYLOAD];
};

struct frame_parser {
    uint8_t state;
    uint8_t pos;
    uint8_t sum;
    struct frame frame;
};

#define FRAME_MAX_BYTES (FRAME_MAX_PAYLOAD + 6)

/* Encode f into out (FRAME_MAX_BYTES); returns the byte count */
uint8_t frame_encode(const struct frame *f, uint8_t *out);

/* Feed one received byte; true when p->frame holds a complete, valid frame.
 * Garbage and frames with a bad sum are dropped until the next SYNC. */
bool frame_feed(struct frame_parser *p, uint8_t byte);
/* True between frames, so the next SYNC byte starts one */
bool frame_idle(const struct frame_parser *p);

/* Little-endian payload packing; each returns the next offset */
uint8_t put_u8(struct frame *f, uint8_t at, uint8_t v);
uint8_t put_u16(struct frame *f, uint8_t at, uint16_t v);
uint8_t put_u32(struct frame *f, uint8_t at, uint32_t v);
uint8_t put_u64(struct frame *f, uint8_t at, uint64_t v);
uint8_t put_f32(struct frame *f, uint8_t at, float v);
uint16_t get_u16(const struct frame *f, uint8_t at);
uint32_t get_u32(const struct frame *f, uint8_t at);
uint64_t get_u64(const struct frame *f, uint8_t at);
float get_f32(const struct frame *f, uint8_t at);

#endif /* RTOS_FRAME_H */
