#include <unity.h>
#include "battery.h"

void setUp() {}
void tearDown() {}

void test_empty_and_below() {
    TEST_ASSERT_EQUAL_UINT8(0, battery_pct(0));
    TEST_ASSERT_EQUAL_UINT8(0, battery_pct(3000));
    TEST_ASSERT_EQUAL_UINT8(0, battery_pct(3300));
}

void test_full_and_above() {
    TEST_ASSERT_EQUAL_UINT8(100, battery_pct(4150));
    TEST_ASSERT_EQUAL_UINT8(100, battery_pct(4300));
}

void test_in_between() {
    TEST_ASSERT_EQUAL_UINT8(50, battery_pct(3725));
    TEST_ASSERT_EQUAL_UINT8(99, battery_pct(4149));  // 100 only when it's really full
}

// The app sleeps below 5%.
void test_around_the_low_limit() {
    TEST_ASSERT_EQUAL_UINT8(4, battery_pct(3342));
    TEST_ASSERT_EQUAL_UINT8(5, battery_pct(3343));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_empty_and_below);
    RUN_TEST(test_full_and_above);
    RUN_TEST(test_in_between);
    RUN_TEST(test_around_the_low_limit);
    return UNITY_END();
}
