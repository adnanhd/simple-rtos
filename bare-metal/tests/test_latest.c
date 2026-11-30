#include "unity.h"
#include "latest.h"
#include "host_kernel.h"

struct pair {
    uint32_t a, b;
};

static struct pair store;
static Latest_t l;

void setUp(void) {
    store = (struct pair){ 7, 8 };
    latest_init(&l, &store, sizeof store);
}

void tearDown(void) { }

void test_get_before_put_is_the_initial_value(void) {
    struct pair out = { 0, 0 };
    TEST_ASSERT_EQUAL_UINT32(0, latest_get(&l, &out));
    TEST_ASSERT_EQUAL_UINT32(7, out.a);
    TEST_ASSERT_EQUAL_UINT32(8, out.b);
}

void test_get_returns_the_last_put_and_counts_versions(void) {
    struct pair v = { 1, 2 }, out;
    latest_put(&l, &v);
    v = (struct pair){ 3, 4 };
    latest_put(&l, &v);
    TEST_ASSERT_EQUAL_UINT32(2, latest_get(&l, &out));
    TEST_ASSERT_EQUAL_UINT32(3, out.a);
    TEST_ASSERT_EQUAL_UINT32(4, out.b);
}

void test_put_copies_the_value(void) {
    struct pair v = { 1, 2 }, out;
    latest_put(&l, &v);
    v.a = 99;
    latest_get(&l, &out);
    TEST_ASSERT_EQUAL_UINT32(1, out.a);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_get_before_put_is_the_initial_value);
    RUN_TEST(test_get_returns_the_last_put_and_counts_versions);
    RUN_TEST(test_put_copies_the_value);
    return UNITY_END();
}
