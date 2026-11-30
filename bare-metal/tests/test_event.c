#include "unity.h"
#include "event.h"
#include "scheduler.h"
#include "host_kernel.h"

static int yield_called;
void task_yield(void) { yield_called++; }

static Event_t e;

void setUp(void) {
    scheduler_init();
    event_init(&e);
    yield_called = 0;
}

void tearDown(void) { }

void test_wait_on_set_event_returns_at_once(void) {
    TCB_t *t = host_current(3);
    event_set(&e);
    event_wait(&e);
    TEST_ASSERT_EQUAL(TASK_STATE_RUNNING, t->state);
    TEST_ASSERT_NULL(e.waiting);
}

void test_wait_blocks_until_set(void) {
    TCB_t *t = host_current(3);
    event_wait(&e);
    TEST_ASSERT_EQUAL(TASK_STATE_BLOCKED, t->state);
    TEST_ASSERT_EQUAL_PTR(t, e.waiting);
}

void test_set_releases_every_waiter_in_order(void) {
    TCB_t *a = host_current(4);
    event_wait(&e);
    TCB_t *b = host_current(4);
    event_wait(&e);
    TCB_t *c = host_current(4);
    event_wait(&e);
    host_current(4);
    event_set(&e);
    TEST_ASSERT_NULL(e.waiting);
    TEST_ASSERT_EQUAL_PTR(a, scheduler_select_next());
    TEST_ASSERT_EQUAL_PTR(b, scheduler_select_next());
    TEST_ASSERT_EQUAL_PTR(c, scheduler_select_next());
}

void test_set_yields_to_a_higher_waiter_only(void) {
    host_current(5);
    event_wait(&e);
    host_current(3);
    yield_called = 0;
    event_set(&e);
    TEST_ASSERT_EQUAL_INT(0, yield_called);

    event_init(&e);
    host_current(1);
    event_wait(&e);
    host_current(3);
    yield_called = 0;
    event_set(&e);
    TEST_ASSERT_EQUAL_INT(1, yield_called);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_wait_on_set_event_returns_at_once);
    RUN_TEST(test_wait_blocks_until_set);
    RUN_TEST(test_set_releases_every_waiter_in_order);
    RUN_TEST(test_set_yields_to_a_higher_waiter_only);
    return UNITY_END();
}
