#include <unity.h>

#include "core/pollpause.h"

void setUp() {}
void tearDown() {}

static const long T = 1760000000;  // a valid wall-clock time (2025)

static void test_nothing_is_discarded_before_any_pause() {
  core::PollPause p;
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_FALSE(p.discards(T));
}

static void test_messages_from_the_pause_are_discarded_while_it_runs() {
  core::PollPause p;
  p.begin(T);
  TEST_ASSERT_TRUE(p.active());
  TEST_ASSERT_TRUE(p.discards(T));
  TEST_ASSERT_TRUE(p.discards(T + 30));
  TEST_ASSERT_FALSE(p.discards(T - 1));  // sent before the scan started
}

static void test_after_the_pause_only_its_window_is_discarded() {
  core::PollPause p;
  p.begin(T);
  p.end(T + 40);
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_FALSE(p.discards(T - 1));
  TEST_ASSERT_TRUE(p.discards(T));
  TEST_ASSERT_TRUE(p.discards(T + 40));  // same second as the end: dropped, the safe side
  TEST_ASSERT_FALSE(p.discards(T + 41));
}

static void test_unknown_clock_discards_nothing() {
  core::PollPause p;
  p.begin(5);  // NTP not synced yet: seconds since boot
  TEST_ASSERT_TRUE(p.active());
  TEST_ASSERT_FALSE(p.discards(T));
  p.end(T + 40);
  TEST_ASSERT_FALSE(p.discards(T + 20));
}

static void test_a_new_pause_replaces_the_old_window() {
  core::PollPause p;
  p.begin(T);
  p.end(T + 10);
  p.begin(T + 100);
  TEST_ASSERT_FALSE(p.discards(T + 5));
  TEST_ASSERT_TRUE(p.discards(T + 100));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_nothing_is_discarded_before_any_pause);
  RUN_TEST(test_messages_from_the_pause_are_discarded_while_it_runs);
  RUN_TEST(test_after_the_pause_only_its_window_is_discarded);
  RUN_TEST(test_unknown_clock_discards_nothing);
  RUN_TEST(test_a_new_pause_replaces_the_old_window);
  return UNITY_END();
}
