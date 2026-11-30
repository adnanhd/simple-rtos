#include "unity.h"
#include "frame.h"

void setUp(void) { }
void tearDown(void) { }

static bool feed_all(struct frame_parser *p, const uint8_t *bytes, uint8_t n) {
    bool done = false;
    for (uint8_t i = 0; i < n; i++)
        done = frame_feed(p, bytes[i]);
    return done;
}

void test_frame_round_trip(void) {
    struct frame f = { .dst = 3, .src = 1, .type = 'Q', .len = 26 };
    put_u16(&f, 0, 513);
    put_u64(&f, 2, 0x0102030405060708ull);
    put_f32(&f, 10, -1.5f);
    uint8_t bytes[FRAME_MAX_BYTES];
    uint8_t n = frame_encode(&f, bytes);
    TEST_ASSERT_EQUAL_UINT8(32, n);

    struct frame_parser p = { 0 };
    TEST_ASSERT_TRUE(feed_all(&p, bytes, n));
    TEST_ASSERT_EQUAL_UINT8(3, p.frame.dst);
    TEST_ASSERT_EQUAL_UINT8('Q', p.frame.type);
    TEST_ASSERT_EQUAL_UINT16(513, get_u16(&p.frame, 0));
    TEST_ASSERT_TRUE(get_u64(&p.frame, 2) == 0x0102030405060708ull);
    TEST_ASSERT_EQUAL_FLOAT(-1.5f, get_f32(&p.frame, 10));
}

void test_frame_bad_sum_dropped_then_next_accepted(void) {
    struct frame f = { .dst = 0, .src = 2, .type = 'P', .len = 10 };
    uint8_t bytes[FRAME_MAX_BYTES];
    uint8_t n = frame_encode(&f, bytes);
    struct frame_parser p = { 0 };
    bytes[n - 1] ^= 0xFF;
    TEST_ASSERT_FALSE(feed_all(&p, bytes, n));
    bytes[n - 1] ^= 0xFF;
    TEST_ASSERT_TRUE(feed_all(&p, bytes, n));
}

void test_frame_oversized_length_ignored(void) {
    uint8_t bytes[] = { FRAME_SYNC, 0, 0, 'X', FRAME_MAX_PAYLOAD + 1 };
    struct frame_parser p = { 0 };
    TEST_ASSERT_FALSE(feed_all(&p, bytes, sizeof(bytes)));
    TEST_ASSERT_TRUE(frame_idle(&p));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_frame_round_trip);
    RUN_TEST(test_frame_bad_sum_dropped_then_next_accepted);
    RUN_TEST(test_frame_oversized_length_ignored);
    return UNITY_END();
}
