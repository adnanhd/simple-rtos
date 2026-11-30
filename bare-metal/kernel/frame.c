#include "frame.h"

enum { WAIT_SYNC, HEADER, PAYLOAD, CHECKSUM };

uint8_t frame_encode(const struct frame *f, uint8_t *out) {
    uint8_t n = 0, sum = 0;
    out[n++] = FRAME_SYNC;
    out[n++] = f->dst;
    out[n++] = f->src;
    out[n++] = f->type;
    out[n++] = f->len;
    for (int i = 0; i < f->len; i++)
        out[n++] = f->payload[i];
    for (int i = 1; i < n; i++)
        sum += out[i];
    out[n++] = sum;
    return n;
}

static void header_byte(struct frame_parser *p, uint8_t byte) {
    uint8_t *fields[4] = { &p->frame.dst, &p->frame.src, &p->frame.type, &p->frame.len };
    *fields[p->pos++] = byte;
    p->sum += byte;
    if (p->pos < 4)
        return;
    p->pos = 0;
    if (p->frame.len > FRAME_MAX_PAYLOAD)
        p->state = WAIT_SYNC;
    else
        p->state = p->frame.len ? PAYLOAD : CHECKSUM;
}

bool frame_feed(struct frame_parser *p, uint8_t byte) {
    switch (p->state) {
    case WAIT_SYNC:
        if (byte == FRAME_SYNC) {
            p->state = HEADER;
            p->pos = 0;
            p->sum = 0;
        }
        return false;
    case HEADER:
        header_byte(p, byte);
        return false;
    case PAYLOAD:
        p->frame.payload[p->pos++] = byte;
        p->sum += byte;
        if (p->pos == p->frame.len)
            p->state = CHECKSUM;
        return false;
    default:
        p->state = WAIT_SYNC;
        return byte == p->sum;
    }
}

bool frame_idle(const struct frame_parser *p) {
    return p->state == WAIT_SYNC;
}

uint8_t put_u8(struct frame *f, uint8_t at, uint8_t v) {
    f->payload[at] = v;
    return at + 1;
}

uint8_t put_u16(struct frame *f, uint8_t at, uint16_t v) {
    at = put_u8(f, at, (uint8_t)v);
    return put_u8(f, at, (uint8_t)(v >> 8));
}

uint8_t put_u32(struct frame *f, uint8_t at, uint32_t v) {
    at = put_u16(f, at, (uint16_t)v);
    return put_u16(f, at, (uint16_t)(v >> 16));
}

uint8_t put_u64(struct frame *f, uint8_t at, uint64_t v) {
    at = put_u32(f, at, (uint32_t)v);
    return put_u32(f, at, (uint32_t)(v >> 32));
}

uint8_t put_f32(struct frame *f, uint8_t at, float v) {
    union { float f; uint32_t u; } bits = { .f = v };
    return put_u32(f, at, bits.u);
}

uint16_t get_u16(const struct frame *f, uint8_t at) {
    return (uint16_t)(f->payload[at] | f->payload[at + 1] << 8);
}

uint32_t get_u32(const struct frame *f, uint8_t at) {
    return get_u16(f, at) | (uint32_t)get_u16(f, at + 2) << 16;
}

uint64_t get_u64(const struct frame *f, uint8_t at) {
    return get_u32(f, at) | (uint64_t)get_u32(f, at + 4) << 32;
}

float get_f32(const struct frame *f, uint8_t at) {
    union { uint32_t u; float f; } bits = { .u = get_u32(f, at) };
    return bits.f;
}
