#include "unity.h"
#include "mutex.h"
#include "scheduler.h"
#include "host_kernel.h"

static int yield_called;
void task_yield(void) { yield_called++; }

static Mutex_t m;

void setUp(void) {
    scheduler_init();
    mutex_init(&m);
    yield_called = 0;
}

void tearDown(void) { }

void test_lock_free_mutex_takes_it(void) {
    TCB_t *a = host_task(3);
    host_run(a);
    mutex_lock(&m);
    TEST_ASSERT_EQUAL_PTR(a, m.owner);
    TEST_ASSERT_EQUAL_INT(0, yield_called);
}

void test_higher_waiter_raises_owner(void) {
    TCB_t *low = host_task(5), *high = host_task(1);
    host_run(low);
    mutex_lock(&m);
    host_run(high);
    mutex_lock(&m);
    TEST_ASSERT_EQUAL(TASK_STATE_BLOCKED, high->state);
    TEST_ASSERT_EQUAL_UINT8(1, low->priority);
    TEST_ASSERT_EQUAL_PTR(high, m.waiting);
}

void test_lower_waiter_leaves_owner_priority(void) {
    TCB_t *owner = host_task(2), *waiter = host_task(6);
    host_run(owner);
    mutex_lock(&m);
    host_run(waiter);
    mutex_lock(&m);
    TEST_ASSERT_EQUAL_UINT8(2, owner->priority);
}

void test_unlock_restores_and_hands_over(void) {
    TCB_t *low = host_task(5), *high = host_task(1);
    host_run(low);
    mutex_lock(&m);
    host_run(high);
    mutex_lock(&m);
    host_run(low);
    int before = yield_called;
    mutex_unlock(&m);
    TEST_ASSERT_EQUAL_UINT8(5, low->priority);
    TEST_ASSERT_EQUAL_PTR(high, m.owner);
    TEST_ASSERT_EQUAL(TASK_STATE_READY, high->state);
    TEST_ASSERT_EQUAL_INT(before + 1, yield_called);
}

void test_new_owner_inherits_remaining_waiters(void) {
    TCB_t *owner = host_task(4), *first = host_task(5), *urgent = host_task(0);
    host_run(owner);
    mutex_lock(&m);
    host_run(first);
    mutex_lock(&m);
    host_run(urgent);
    mutex_lock(&m);
    host_run(owner);
    mutex_unlock(&m);
    /* first came first and gets it, but runs at urgent's priority */
    TEST_ASSERT_EQUAL_PTR(first, m.owner);
    TEST_ASSERT_EQUAL_UINT8(0, first->priority);
    TEST_ASSERT_EQUAL_PTR(urgent, m.waiting);
}

void test_set_priority_moves_ready_task(void) {
    TCB_t *a = host_task(4), *b = host_task(2);
    scheduler_add_task(a);
    scheduler_add_task(b);
    scheduler_set_priority(a, 1);
    TEST_ASSERT_EQUAL_PTR(a, scheduler_select_next());
    TEST_ASSERT_EQUAL_PTR(b, scheduler_select_next());
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_lock_free_mutex_takes_it);
    RUN_TEST(test_higher_waiter_raises_owner);
    RUN_TEST(test_lower_waiter_leaves_owner_priority);
    RUN_TEST(test_unlock_restores_and_hands_over);
    RUN_TEST(test_new_owner_inherits_remaining_waiters);
    RUN_TEST(test_set_priority_moves_ready_task);
    return UNITY_END();
}
