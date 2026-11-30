#include "unity.h"
#include "clock.h"

void setUp(void) { }
void tearDown(void) { }

void test_oscillator_applies_ppm_and_offset(void) {
    struct oscillator o = { .ppm = 200, .offset_us = -5000 };
    TEST_ASSERT_TRUE(oscillator_time(&o, 1000000) == 1000000 + 200 - 5000);
}

/* Node clock at ppm/offset, reference node 0 ideal, symmetric delay d:
 * the estimate must match exactly once two exchanges give the rate. */
void test_sync_recovers_offset_and_rate(void) {
    struct oscillator node = { .ppm = 150, .offset_us = 250000 };
    struct clock_sync s;
    clock_sync_init(&s);
    uint32_t half_rtt;
    for (int k = 0; k < 5; k++) {
        uint64_t raw = 1000000 + (uint64_t)k * 100000;
        int64_t t1 = oscillator_time(&node, raw);
        int64_t t2 = (int64_t)raw + 300, t3 = t2 + 50;
        int64_t t4 = oscillator_time(&node, raw + 650);
        clock_sync_add(&s, t1, t2, t3, t4, &half_rtt);
    }
    TEST_ASSERT_EQUAL_UINT32(300, half_rtt);
    uint64_t later = 2000000;
    int64_t error = clock_sync_time(&s, oscillator_time(&node, later)) - (int64_t)later;
    TEST_ASSERT_TRUE(error >= -2 && error <= 2);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_oscillator_applies_ppm_and_offset);
    RUN_TEST(test_sync_recovers_offset_and_rate);
    return UNITY_END();
}
