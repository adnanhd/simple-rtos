#include <setjmp.h>
#include "unity.h"
#include "ipc.h"
#include "mem.h"
#include "scheduler.h"

/* Host stubs */
uint32_t irq_disable(void) { return 0; }
void irq_restore(uint32_t flags) { (void)flags; }

/* task_yield either parks the caller (longjmp back to the test, as if
 * switched away for good) or runs on_yield to play the other tasks. */
static int yield_called;
static int park_on_yield;
static jmp_buf park;
static void (*on_yield)(int call);

void task_yield(void) {
    yield_called++;
    if (on_yield)
        on_yield(yield_called);
    if (park_on_yield)
        longjmp(park, 1);
}

extern TCB_t *scheduler_get_task_pool(void);

static IPC_t queue;

static TCB_t *new_task(uint8_t priority) {
    TCB_t *pool = scheduler_get_task_pool();
    for (int i = 0; i < MAX_TASKS; i++) {
        if (pool[i].state == TASK_STATE_DEAD) {
            pool[i].priority = priority;
            pool[i].state = TASK_STATE_RUNNING;
            pool[i].next = NULL;
            return &pool[i];
        }
    }
    return NULL;
}

static TCB_t *setup_current_task(uint8_t priority) {
    current_tcb = new_task(priority);
    return current_tcb;
}

void setUp(void) {
    init_allocator();
    scheduler_init();
    yield_called = 0;
    park_on_yield = 0;
    on_yield = NULL;
    ipc_init(&queue, 4);
    setup_current_task(1);
}

void tearDown(void) {
    ipc_destroy(&queue);
}

void test_init_and_destroy(void) {
    IPC_t q;
    int ret = ipc_init(&q, 8);
    TEST_ASSERT_EQUAL_INT(0, ret);
    TEST_ASSERT_EQUAL_UINT(8, q.capacity);
    TEST_ASSERT_EQUAL_UINT(0, q.count);
    TEST_ASSERT_NULL(q.waitingConsumers);
    TEST_ASSERT_NULL(q.waitingProducers);
    ipc_destroy(&q);
}

void test_send_receive_single(void) {
    int msg = 42;
    ipc_send(&queue, &msg);
    TEST_ASSERT_EQUAL_UINT(1, queue.count);

    void *received;
    ipc_receive(&queue, &received);
    TEST_ASSERT_EQUAL_PTR(&msg, received);
    TEST_ASSERT_EQUAL_UINT(0, queue.count);
}

void test_send_receive_fifo_order(void) {
    int a = 1, b = 2, c = 3;
    ipc_send(&queue, &a);
    ipc_send(&queue, &b);
    ipc_send(&queue, &c);

    void *r;
    ipc_receive(&queue, &r);
    TEST_ASSERT_EQUAL_PTR(&a, r);
    ipc_receive(&queue, &r);
    TEST_ASSERT_EQUAL_PTR(&b, r);
    ipc_receive(&queue, &r);
    TEST_ASSERT_EQUAL_PTR(&c, r);
}

void test_fill_to_capacity(void) {
    int msgs[4] = {10, 20, 30, 40};
    for (int i = 0; i < 4; i++)
        ipc_send(&queue, &msgs[i]);
    TEST_ASSERT_EQUAL_UINT(4, queue.count);

    /* Verify all come back in order */
    for (int i = 0; i < 4; i++) {
        void *r;
        ipc_receive(&queue, &r);
        TEST_ASSERT_EQUAL_PTR(&msgs[i], r);
    }
}

void test_receive_empty_blocks(void) {
    TCB_t *task = setup_current_task(1);

    void *r;
    park_on_yield = 1;
    if (setjmp(park) == 0) {
        ipc_receive(&queue, &r);
        TEST_FAIL_MESSAGE("receive returned on an empty queue");
    }

    TEST_ASSERT_EQUAL_INT(1, yield_called);
    TEST_ASSERT_EQUAL(TASK_STATE_BLOCKED, task->state);
    TEST_ASSERT_EQUAL_PTR(task, queue.waitingConsumers);
}

void test_send_full_blocks(void) {
    int msgs[4] = {1, 2, 3, 4};
    for (int i = 0; i < 4; i++)
        ipc_send(&queue, &msgs[i]);

    TCB_t *task = setup_current_task(1);
    int extra = 5;
    park_on_yield = 1;
    if (setjmp(park) == 0) {
        ipc_send(&queue, &extra);
        TEST_FAIL_MESSAGE("send returned on a full queue");
    }

    TEST_ASSERT_EQUAL_INT(1, yield_called);
    TEST_ASSERT_EQUAL(TASK_STATE_BLOCKED, task->state);
    TEST_ASSERT_EQUAL_PTR(task, queue.waitingProducers);
    TEST_ASSERT_EQUAL_UINT(4, queue.count);
}

void test_send_unblocks_consumer(void) {
    TCB_t *consumer = setup_current_task(1);
    void *r;
    park_on_yield = 1;
    if (setjmp(park) == 0)
        ipc_receive(&queue, &r);
    park_on_yield = 0;
    TEST_ASSERT_EQUAL(TASK_STATE_BLOCKED, consumer->state);

    setup_current_task(1);
    int msg = 99;
    ipc_send(&queue, &msg);
    TEST_ASSERT_EQUAL(TASK_STATE_READY, consumer->state);
    TEST_ASSERT_NULL(queue.waitingConsumers);
}

void test_waiters_wake_in_arrival_order(void) {
    void *r;
    TCB_t *first = setup_current_task(1);
    park_on_yield = 1;
    if (setjmp(park) == 0)
        ipc_receive(&queue, &r);
    TCB_t *second = setup_current_task(1);
    if (setjmp(park) == 0)
        ipc_receive(&queue, &r);
    park_on_yield = 0;

    setup_current_task(1);
    int msg = 7;
    ipc_send(&queue, &msg);
    TEST_ASSERT_EQUAL(TASK_STATE_READY, first->state);
    TEST_ASSERT_EQUAL(TASK_STATE_BLOCKED, second->state);
    TEST_ASSERT_EQUAL_PTR(second, queue.waitingConsumers);
}

void test_waking_higher_priority_yields(void) {
    void *r;
    TCB_t *consumer = setup_current_task(0);
    park_on_yield = 1;
    if (setjmp(park) == 0)
        ipc_receive(&queue, &r);
    park_on_yield = 0;

    setup_current_task(2);
    int msg = 1;
    ipc_send(&queue, &msg);
    TEST_ASSERT_EQUAL(TASK_STATE_READY, consumer->state);
    TEST_ASSERT_EQUAL_INT(2, yield_called);
}

void test_waking_equal_priority_does_not_yield(void) {
    void *r;
    setup_current_task(1);
    park_on_yield = 1;
    if (setjmp(park) == 0)
        ipc_receive(&queue, &r);
    park_on_yield = 0;

    setup_current_task(1);
    int msg = 1;
    ipc_send(&queue, &msg);
    TEST_ASSERT_EQUAL_INT(1, yield_called);
}

/* Peers for the re-check tests: all priority 1, so nobody yields to them */
static TCB_t *blocked, *peer_a, *peer_b;
static int m[4], late, mine;

static void run_as(TCB_t *t) { current_tcb = t; }

/* The woken task is dequeued and resumed, as the scheduler would do */
static void resume_blocked(void) {
    TEST_ASSERT_EQUAL_PTR(blocked, scheduler_select_next());
}

/* While the producer sleeps on a full queue: a consumer frees one slot,
 * then a second producer takes it before the first one runs. */
static void steal_free_slot(int call) {
    void *r;
    run_as(peer_a);
    ipc_receive(&queue, &r);
    if (call == 1) {
        run_as(peer_b);
        ipc_send(&queue, &late);
    }
    resume_blocked();
}

void test_send_rechecks_after_wake(void) {
    for (int i = 0; i < 4; i++)
        ipc_send(&queue, &m[i]);
    peer_a = new_task(1);
    peer_b = new_task(1);
    blocked = setup_current_task(1);
    on_yield = steal_free_slot;

    ipc_send(&queue, &mine);
    on_yield = NULL;

    TEST_ASSERT_EQUAL_INT(2, yield_called);
    TEST_ASSERT_EQUAL_UINT(4, queue.count);
    void *r;
    void *want[4] = {&m[2], &m[3], &late, &mine};
    for (int i = 0; i < 4; i++) {
        ipc_receive(&queue, &r);
        TEST_ASSERT_EQUAL_PTR(want[i], r);
    }
}

/* While the consumer sleeps on an empty queue: a producer sends one
 * message, then a second consumer takes it before the first one runs. */
static void steal_message(int call) {
    void *r;
    run_as(peer_a);
    ipc_send(&queue, call == 1 ? (void *)&late : (void *)&mine);
    if (call == 1) {
        run_as(peer_b);
        ipc_receive(&queue, &r);
        TEST_ASSERT_EQUAL_PTR(&late, r);
    }
    resume_blocked();
}

void test_receive_rechecks_after_wake(void) {
    peer_a = new_task(1);
    peer_b = new_task(1);
    blocked = setup_current_task(1);
    on_yield = steal_message;

    void *r = NULL;
    ipc_receive(&queue, &r);
    on_yield = NULL;

    TEST_ASSERT_EQUAL_INT(2, yield_called);
    TEST_ASSERT_EQUAL_PTR(&mine, r);
    TEST_ASSERT_EQUAL_UINT(0, queue.count);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_init_and_destroy);
    RUN_TEST(test_send_receive_single);
    RUN_TEST(test_send_receive_fifo_order);
    RUN_TEST(test_fill_to_capacity);
    RUN_TEST(test_receive_empty_blocks);
    RUN_TEST(test_send_full_blocks);
    RUN_TEST(test_send_unblocks_consumer);
    RUN_TEST(test_waiters_wake_in_arrival_order);
    RUN_TEST(test_waking_higher_priority_yields);
    RUN_TEST(test_waking_equal_priority_does_not_yield);
    RUN_TEST(test_send_rechecks_after_wake);
    RUN_TEST(test_receive_rechecks_after_wake);
    return UNITY_END();
}
