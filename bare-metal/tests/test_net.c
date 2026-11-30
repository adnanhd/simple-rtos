#include "unity.h"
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

static int got, also_got, stamps;
static NetMessage_t last;
static void record(const NetMessage_t *m) { got++; last = *m; }
static void record_too(const NetMessage_t *m) { (void)m; also_got++; }
static void stamp(struct frame *f, uint64_t now) { stamps++; put_u64(f, 0, now); }

void setUp(void) {
    init_allocator();
    scheduler_init();
    host_current(1);
    net_init(stamp);
    got = also_got = stamps = 0;
    now_us = 0;
}

void tearDown(void) { }

static void send_to(uint8_t dst, uint8_t type) {
    struct frame f;
    net_frame(&f, dst, type, 8);
    net_send(&f);
}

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

void test_send_reaches_subscriber_of_its_type(void) {
    net_set_address(2);
    net_subscribe('P', record);
    now_us = 1234;
    send_to(2, 'P');
    now_us = 9999;
    net_poll();
    TEST_ASSERT_EQUAL_INT(1, got);
    TEST_ASSERT_EQUAL_INT(1, stamps);
    TEST_ASSERT_EQUAL_UINT8(2, last.frame.src);
    TEST_ASSERT_TRUE(get_u64(&last.frame, 0) == 1234);
    TEST_ASSERT_TRUE(last.arrived_us == 1234);
}

void test_other_types_not_delivered(void) {
    net_set_address(2);
    net_subscribe('P', record);
    send_to(2, 'Q');
    net_poll();
    TEST_ASSERT_EQUAL_INT(0, got);
}

void test_frame_for_another_node_dropped_broadcast_kept(void) {
    net_set_address(2);
    net_subscribe('P', record);
    send_to(3, 'P');
    send_to(NET_BROADCAST, 'P');
    net_poll();
    TEST_ASSERT_EQUAL_INT(1, got);
    TEST_ASSERT_EQUAL_UINT8(NET_BROADCAST, last.frame.dst);
}

void test_node_without_address_takes_every_frame(void) {
    net_subscribe('A', record);
    send_to(5, 'A');
    net_poll();
    TEST_ASSERT_EQUAL_INT(1, got);
}

void test_every_subscriber_of_a_type_gets_it(void) {
    net_set_address(2);
    net_subscribe('P', record);
    net_subscribe('P', record_too);
    send_to(2, 'P');
    net_poll();
    TEST_ASSERT_EQUAL_INT(1, got);
    TEST_ASSERT_EQUAL_INT(1, also_got);
}

void test_type_out_of_range_refused(void) {
    TEST_ASSERT_EQUAL_INT(-1, net_subscribe(NET_TYPES, record));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_frame_round_trip);
    RUN_TEST(test_frame_bad_sum_dropped_then_next_accepted);
    RUN_TEST(test_frame_oversized_length_ignored);
    RUN_TEST(test_send_reaches_subscriber_of_its_type);
    RUN_TEST(test_other_types_not_delivered);
    RUN_TEST(test_frame_for_another_node_dropped_broadcast_kept);
    RUN_TEST(test_node_without_address_takes_every_frame);
    RUN_TEST(test_every_subscriber_of_a_type_gets_it);
    RUN_TEST(test_type_out_of_range_refused);
    return UNITY_END();
}
