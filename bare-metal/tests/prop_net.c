#include "prop.h"
#include "frame.h"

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

int main(void) {
    struct op_shape stream = { .len_bits = 7, .kind_bits = 1, .arg_bits = 32 };
    return prop_check("frame parser yields exactly the frames sent",
                      prop_parser_yields_sent_frames, &stream, 500);
}
