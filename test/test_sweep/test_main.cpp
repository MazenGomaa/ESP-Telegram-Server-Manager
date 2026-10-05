#include <unity.h>

#include <algorithm>
#include <vector>

#include "core/sweep.h"

using core::PacedSweep;

void setUp() {}
void tearDown() {}

static bool has(const std::vector<int> &v, int x) {
  return std::find(v.begin(), v.end(), x) != v.end();
}

static void test_requests_are_spaced_by_the_gap() {
  PacedSweep s(1, 3, -1, 150, 600);
  TEST_ASSERT_EQUAL(1, s.nextRequest(1000));
  TEST_ASSERT_EQUAL(-1, s.nextRequest(1000));
  TEST_ASSERT_EQUAL(-1, s.nextRequest(1149));
  TEST_ASSERT_EQUAL(2, s.nextRequest(1150));
  TEST_ASSERT_EQUAL(-1, s.nextRequest(1299));
  TEST_ASSERT_EQUAL(3, s.nextRequest(1300));
  TEST_ASSERT_EQUAL(-1, s.nextRequest(9999));
}

static void test_first_request_goes_out_immediately_even_at_time_zero() {
  PacedSweep s(5, 6, -1, 150, 600);
  TEST_ASSERT_EQUAL(5, s.nextRequest(0));
  TEST_ASSERT_EQUAL(-1, s.nextRequest(100));
}

static void test_skipped_address_is_never_requested_and_costs_no_time() {
  PacedSweep s(1, 4, 2, 150, 600);
  TEST_ASSERT_EQUAL(1, s.nextRequest(0));
  TEST_ASSERT_EQUAL(3, s.nextRequest(150));
  TEST_ASSERT_EQUAL(4, s.nextRequest(300));
  TEST_ASSERT_FALSE(has(s.awaiting(300), 2));

  PacedSweep onlySelf(7, 7, 7, 150, 600);
  TEST_ASSERT_EQUAL(-1, onlySelf.nextRequest(0));
  TEST_ASSERT_TRUE(onlySelf.finished());

  PacedSweep selfLast(1, 2, 2, 150, 600);
  TEST_ASSERT_EQUAL(1, selfLast.nextRequest(0));
  selfLast.answered(1);
  TEST_ASSERT_TRUE(selfLast.finished());
}

static void test_awaiting_lists_requested_unanswered_addresses() {
  PacedSweep s(1, 3, -1, 150, 600);
  TEST_ASSERT_EQUAL(0, (int)s.awaiting(0).size());
  s.nextRequest(0);
  s.nextRequest(150);
  std::vector<int> a = s.awaiting(200);
  TEST_ASSERT_EQUAL(2, (int)a.size());
  TEST_ASSERT_TRUE(has(a, 1));
  TEST_ASSERT_TRUE(has(a, 2));

  s.answered(1);
  a = s.awaiting(250);
  TEST_ASSERT_EQUAL(1, (int)a.size());
  TEST_ASSERT_TRUE(has(a, 2));
}

static void test_address_expires_after_its_wait() {
  PacedSweep s(1, 1, -1, 150, 600);
  s.nextRequest(1000);
  TEST_ASSERT_TRUE(has(s.awaiting(1600), 1));   // exactly at the limit: still waiting
  TEST_ASSERT_FALSE(s.finished());
  TEST_ASSERT_TRUE(has(s.awaiting(1601), 1));   // past it: returned one last time
  TEST_ASSERT_EQUAL(0, (int)s.awaiting(1602).size());
  TEST_ASSERT_TRUE(s.finished());
}

static void test_a_delayed_caller_still_gets_one_look_at_every_address() {
  // Requests go out, then the loop is blocked for 5 s by another command.
  PacedSweep s(1, 2, -1, 150, 600);
  s.nextRequest(0);
  s.nextRequest(150);
  TEST_ASSERT_FALSE(s.finished());              // not finished before they have been looked at
  std::vector<int> a = s.awaiting(5150);
  TEST_ASSERT_EQUAL(2, (int)a.size());          // both handed back for one last look
  TEST_ASSERT_TRUE(has(a, 1));
  TEST_ASSERT_TRUE(has(a, 2));
  TEST_ASSERT_TRUE(s.finished());               // the caller now holds the final list
  TEST_ASSERT_EQUAL(0, (int)s.awaiting(5160).size());
}

static void test_finishes_early_when_everything_answers() {
  PacedSweep s(1, 2, -1, 150, 600);
  TEST_ASSERT_FALSE(s.finished());
  s.nextRequest(0);
  s.answered(1);
  TEST_ASSERT_FALSE(s.finished());              // address 2 not sent yet
  s.nextRequest(150);
  s.answered(2);
  TEST_ASSERT_TRUE(s.finished());
}

static void test_stop_ends_the_sweep() {
  PacedSweep s(1, 254, -1, 150, 600);
  s.nextRequest(0);
  s.nextRequest(150);
  s.stop();
  TEST_ASSERT_TRUE(s.finished());
  TEST_ASSERT_EQUAL(-1, s.nextRequest(10000));
  TEST_ASSERT_EQUAL(0, (int)s.awaiting(10000).size());
}

static void test_answered_ignores_addresses_outside_the_range_or_not_requested() {
  PacedSweep s(10, 12, -1, 150, 600);
  s.answered(9);
  s.answered(13);
  s.answered(11);                               // not requested yet: must still be requested
  TEST_ASSERT_EQUAL(10, s.nextRequest(0));
  TEST_ASSERT_EQUAL(11, s.nextRequest(150));
}

static void test_empty_range_is_finished_at_once() {
  PacedSweep s(5, 4, -1, 150, 600);
  TEST_ASSERT_TRUE(s.finished());
  TEST_ASSERT_EQUAL(-1, s.nextRequest(0));
  TEST_ASSERT_EQUAL(0UL, s.expectedDurationMs());
}

static void test_survives_clock_wraparound() {
  unsigned long t = 0xFFFFFFFFUL - 100;
  PacedSweep s(1, 2, -1, 150, 600);
  TEST_ASSERT_EQUAL(1, s.nextRequest(t));
  TEST_ASSERT_EQUAL(-1, s.nextRequest(t + 100));
  TEST_ASSERT_EQUAL(2, s.nextRequest(t + 150));  // wraps past zero where unsigned long is 32-bit
  TEST_ASSERT_EQUAL(2, (int)s.awaiting(t + 200).size());
  TEST_ASSERT_FALSE(s.finished());
}

static void test_expected_duration() {
  TEST_ASSERT_EQUAL(600UL, PacedSweep(1, 1, -1, 150, 600).expectedDurationMs());
  TEST_ASSERT_EQUAL(49UL * 150 + 600, PacedSweep(1, 50, -1, 150, 600).expectedDurationMs());
  TEST_ASSERT_EQUAL(253UL * 150 + 600, PacedSweep(1, 254, -1, 150, 600).expectedDurationMs());
}

static void test_full_sweep_driven_every_10ms_finds_all_and_ends_on_time() {
  PacedSweep s(1, 50, 12, 150, 600);
  std::vector<int> requested;
  unsigned long now = 0;
  while (!s.finished() && now < 60000) {
    int a = s.nextRequest(now);
    if (a >= 0) requested.push_back(a);
    s.awaiting(now);
    now += 10;
  }
  TEST_ASSERT_EQUAL(49, (int)requested.size());
  TEST_ASSERT_FALSE(has(requested, 12));
  TEST_ASSERT_TRUE(now <= 49UL * 150 + 600 + 50);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_requests_are_spaced_by_the_gap);
  RUN_TEST(test_first_request_goes_out_immediately_even_at_time_zero);
  RUN_TEST(test_skipped_address_is_never_requested_and_costs_no_time);
  RUN_TEST(test_awaiting_lists_requested_unanswered_addresses);
  RUN_TEST(test_address_expires_after_its_wait);
  RUN_TEST(test_a_delayed_caller_still_gets_one_look_at_every_address);
  RUN_TEST(test_finishes_early_when_everything_answers);
  RUN_TEST(test_stop_ends_the_sweep);
  RUN_TEST(test_answered_ignores_addresses_outside_the_range_or_not_requested);
  RUN_TEST(test_empty_range_is_finished_at_once);
  RUN_TEST(test_survives_clock_wraparound);
  RUN_TEST(test_expected_duration);
  RUN_TEST(test_full_sweep_driven_every_10ms_finds_all_and_ends_on_time);
  return UNITY_END();
}
