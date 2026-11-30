#include "unity.h"
#include "periodic.h"
#include "scheduler.h"
#include "host_kernel.h"

/* Fake clock: 1 ms ticks; a release starts late_us after it is due, or
 * when the last job ended if that is later */
static uint64_t now_us;
static uint32_t late_us;
uint64_t timer_now_us(void) { return now_us; }
uint32_t timer_tick_us(void) { return 1000; }
void task_delay_until(uint32_t *wake, uint32_t period) {
    *wake += period;
    uint64_t due = (uint64_t)*wake * 1000;
    if (now_us < due)
        now_us = due;
    now_us += late_us;
}

static Periodic_t p;

void setUp(void) {
    scheduler_init();
    now_us = 0;
    late_us = 0;
    periodic_init(&p, 10, 1000);
}

void tearDown(void) { }

static void job(uint32_t late, uint32_t work) {
    late_us = late;
    periodic_wait(&p);
    now_us += work;
    periodic_done(&p);
}

void test_on_time_jobs_have_no_jitter(void) {
    job(0, 200);
    job(0, 200);
    job(0, 200);
    PeriodicStats_t s = periodic_take(&p);
    TEST_ASSERT_EQUAL_UINT32(3, s.jobs);
    TEST_ASSERT_EQUAL_UINT32(0, s.misses);
    TEST_ASSERT_EQUAL_UINT32(0, s.max_jitter_us);
    TEST_ASSERT_EQUAL_UINT32(200, s.max_response_us);
}

void test_late_start_is_jitter_and_adds_to_response(void) {
    job(0, 100);
    job(300, 100);
    PeriodicStats_t s = periodic_take(&p);
    TEST_ASSERT_EQUAL_UINT32(300, s.max_jitter_us);
    TEST_ASSERT_EQUAL_UINT32(400, s.max_response_us);
    TEST_ASSERT_EQUAL_UINT32(0, s.misses);
}

void test_response_past_deadline_is_a_miss(void) {
    job(0, 1500);
    job(0, 1000);
    TEST_ASSERT_EQUAL_UINT32(1, periodic_take(&p).misses);
}

void test_no_deadline_never_misses(void) {
    periodic_init(&p, 10, 0);
    job(0, 50000);
    TEST_ASSERT_EQUAL_UINT32(0, periodic_take(&p).misses);
}

void test_take_starts_afresh(void) {
    job(0, 1500);
    periodic_take(&p);
    PeriodicStats_t s = periodic_take(&p);
    TEST_ASSERT_EQUAL_UINT32(0, s.jobs);
    TEST_ASSERT_EQUAL_UINT32(0, s.misses);
    TEST_ASSERT_EQUAL_UINT32(0, s.max_response_us);
}

void test_skipped_job_not_counted_and_releases_keep_their_times(void) {
    job(0, 100);
    periodic_wait(&p);          /* skipped: no periodic_done */
    job(0, 100);
    PeriodicStats_t s = periodic_take(&p);
    TEST_ASSERT_EQUAL_UINT32(2, s.jobs);
    TEST_ASSERT_EQUAL_UINT32(0, s.max_jitter_us);
    TEST_ASSERT_EQUAL_UINT32(100, s.max_response_us);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_on_time_jobs_have_no_jitter);
    RUN_TEST(test_late_start_is_jitter_and_adds_to_response);
    RUN_TEST(test_response_past_deadline_is_a_miss);
    RUN_TEST(test_no_deadline_never_misses);
    RUN_TEST(test_take_starts_afresh);
    RUN_TEST(test_skipped_job_not_counted_and_releases_keep_their_times);
    return UNITY_END();
}
