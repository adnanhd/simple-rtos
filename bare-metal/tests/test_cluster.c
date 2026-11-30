#include <math.h>
#include "unity.h"
#include "clock.h"
#include "model.h"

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

void test_sigmoid_matches_libm(void) {
    for (float z = -15.0f; z <= 15.0f; z += 0.25f)
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f / (1.0f + expf(-z)), sigmoid(z));
}

/* Federated rounds over five simulated nodes beat the all-normal guess */
void test_training_beats_baseline(void) {
    static struct sample data[5][256];
    struct sensor sensors[5];
    for (int node = 0; node < 5; node++) {
        sensor_init(&sensors[node], (uint8_t)node);
        for (int i = 0; i < 3000 + 256; i++) {
            sensor_read(&sensors[node]);
            if (i >= 3000) {
                features(&sensors[node], data[node][i - 3000].x);
                data[node][i - 3000].y = sensors[node].fault;
            }
        }
    }
    float w[NWEIGHT] = { 0 }, brier;
    uint16_t correct;
    uint32_t base = 0, trained = 0;
    for (int node = 0; node < 5; node++) {
        evaluate(w, data[node], 256, &brier, &correct);
        base += correct;
    }
    for (int round = 0; round < 20; round++) {
        float sum[NWEIGHT] = { 0 }, dw[NWEIGHT];
        for (int node = 0; node < 5; node++) {
            train_local(w, data[node], 256, 10, 0.05f, dw);
            for (int j = 0; j < NWEIGHT; j++)
                sum[j] += dw[j] / 5;
        }
        for (int j = 0; j < NWEIGHT; j++)
            w[j] += sum[j];
    }
    for (int node = 0; node < 5; node++) {
        evaluate(w, data[node], 256, &brier, &correct);
        trained += correct;
    }
    TEST_ASSERT_GREATER_THAN_UINT32(base, trained);
    TEST_ASSERT_GREATER_THAN_UINT32(5 * 256 * 90 / 100, trained);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_oscillator_applies_ppm_and_offset);
    RUN_TEST(test_sync_recovers_offset_and_rate);
    RUN_TEST(test_sigmoid_matches_libm);
    RUN_TEST(test_training_beats_baseline);
    return UNITY_END();
}
