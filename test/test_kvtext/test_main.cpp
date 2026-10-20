#include <unity.h>

#include "core/kvtext.h"

using core::KvMap;

void setUp() {}
void tearDown() {}

static void test_empty_table_is_empty_text() {
  TEST_ASSERT_EQUAL_STRING("", core::encodeKv(KvMap()).c_str());
  TEST_ASSERT_EQUAL(0, (int)core::decodeKv("").size());
}

static void test_plain_entries_are_readable_lines() {
  KvMap kv;
  kv["count"] = "2";
  kv["dev0_ip"] = "192.168.1.9";
  kv["dev0_mac"] = "AA:BB:CC:DD:EE:FF";
  TEST_ASSERT_EQUAL_STRING("count=2\ndev0_ip=192.168.1.9\ndev0_mac=AA:BB:CC:DD:EE:FF\n",
                           core::encodeKv(kv).c_str());
}

static void test_round_trip_with_awkward_characters() {
  KvMap kv;
  kv["a=b"] = "x=y=z";
  kv["back\\slash"] = "ends with \\";
  kv["multi"] = "line one\nline two\r\n";
  kv["empty"] = "";
  kv["dev1_name"] = "nas";
  KvMap back = core::decodeKv(core::encodeKv(kv));
  TEST_ASSERT_EQUAL((int)kv.size(), (int)back.size());
  for (const auto &e : kv) {
    TEST_ASSERT_TRUE_MESSAGE(back.count(e.first) == 1, e.first.c_str());
    TEST_ASSERT_EQUAL_STRING(e.second.c_str(), back[e.first].c_str());
  }
}

static void test_malformed_lines_are_skipped() {
  KvMap kv = core::decodeKv("good=1\nno equals sign\n=no key\nbad\\q=2\ntrailing=\\\nalso=ok");
  TEST_ASSERT_EQUAL(2, (int)kv.size());
  TEST_ASSERT_EQUAL_STRING("1", kv["good"].c_str());
  TEST_ASSERT_EQUAL_STRING("ok", kv["also"].c_str());  // last line without newline
}

static void test_value_may_contain_raw_equals_when_read() {
  KvMap kv = core::decodeKv("k=a=b\n");
  TEST_ASSERT_EQUAL_STRING("a=b", kv["k"].c_str());
}

static void test_windows_line_endings_are_not_produced_but_survive() {
  // A file only ever written by encodeKv has no raw \r; one edited by hand
  // might. The \r stays part of the value rather than breaking the line.
  KvMap kv = core::decodeKv("k=v\r\n");
  TEST_ASSERT_EQUAL_STRING("v\r", kv["k"].c_str());
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_empty_table_is_empty_text);
  RUN_TEST(test_plain_entries_are_readable_lines);
  RUN_TEST(test_round_trip_with_awkward_characters);
  RUN_TEST(test_malformed_lines_are_skipped);
  RUN_TEST(test_value_may_contain_raw_equals_when_read);
  RUN_TEST(test_windows_line_endings_are_not_produced_but_survive);
  return UNITY_END();
}
