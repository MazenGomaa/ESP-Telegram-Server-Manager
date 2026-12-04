#include <unity.h>

#include "core/msgage.h"

void setUp() {}
void tearDown() {}

static const long T = 1760000000;  // a valid wall-clock time (2025)

static void test_clock_is_set_only_after_ntp() {
  TEST_ASSERT_FALSE(core::clockIsSet(0));
  TEST_ASSERT_FALSE(core::clockIsSet(5));  // seconds since boot
  TEST_ASSERT_TRUE(core::clockIsSet(T));
}

static void test_messages_within_the_limit_are_not_stale() {
  TEST_ASSERT_FALSE(core::isStale(T, T, 60));
  TEST_ASSERT_FALSE(core::isStale(T + 60, T, 60));  // exactly at the limit: still runs
  TEST_ASSERT_TRUE(core::isStale(T + 61, T, 60));
  TEST_ASSERT_TRUE(core::isStale(T + 3 * 3600, T, 60));
}

static void test_unset_clock_never_makes_a_message_stale() {
  TEST_ASSERT_FALSE(core::isStale(5, T, 60));
  TEST_ASSERT_FALSE(core::isStale(5, 0, 60));
}

static void test_message_dated_in_the_future_is_not_stale() {
  TEST_ASSERT_FALSE(core::isStale(T, T + 30, 60));  // clock slightly behind Telegram's
}

static void test_formatAge() {
  TEST_ASSERT_EQUAL_STRING("0 s", core::formatAge(-3).c_str());
  TEST_ASSERT_EQUAL_STRING("61 s", core::formatAge(61).c_str());
  TEST_ASSERT_EQUAL_STRING("2 min", core::formatAge(120).c_str());
  TEST_ASSERT_EQUAL_STRING("119 min", core::formatAge(2 * 3600 - 1).c_str());
  TEST_ASSERT_EQUAL_STRING("2 h", core::formatAge(2 * 3600).c_str());
  TEST_ASSERT_EQUAL_STRING("47 h", core::formatAge(2 * 86400 - 1).c_str());
  TEST_ASSERT_EQUAL_STRING("2 days", core::formatAge(2 * 86400).c_str());
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_clock_is_set_only_after_ntp);
  RUN_TEST(test_messages_within_the_limit_are_not_stale);
  RUN_TEST(test_unset_clock_never_makes_a_message_stale);
  RUN_TEST(test_message_dated_in_the_future_is_not_stale);
  RUN_TEST(test_formatAge);
  return UNITY_END();
}
