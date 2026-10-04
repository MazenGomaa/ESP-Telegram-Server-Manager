#include <unity.h>

#include "core/text.h"
#include "core/uptime.h"

void setUp() {}
void tearDown() {}

static void test_htmlEscape_escapes_special_characters() {
  TEST_ASSERT_EQUAL_STRING("&lt;b&gt; &amp; x", core::htmlEscape("<b> & x").c_str());
}

static void test_htmlEscape_escapes_ampersand_of_existing_entity() {
  TEST_ASSERT_EQUAL_STRING("&amp;lt;", core::htmlEscape("&lt;").c_str());
}

static void test_htmlEscape_leaves_plain_text_alone() {
  TEST_ASSERT_EQUAL_STRING("living-room_pc 1", core::htmlEscape("living-room_pc 1").c_str());
  TEST_ASSERT_EQUAL_STRING("", core::htmlEscape("").c_str());
}

static void test_isValidMac_accepts_well_formed() {
  TEST_ASSERT_TRUE(core::isValidMac("AA:BB:CC:DD:EE:FF"));
  TEST_ASSERT_TRUE(core::isValidMac("aa:bb:cc:dd:ee:ff"));
  TEST_ASSERT_TRUE(core::isValidMac("01:23:45:67:89:0a"));
}

static void test_isValidMac_rejects_malformed() {
  TEST_ASSERT_FALSE(core::isValidMac(""));
  TEST_ASSERT_FALSE(core::isValidMac("AA:BB:CC:DD:EE"));
  TEST_ASSERT_FALSE(core::isValidMac("AA:BB:CC:DD:EE:FF:00"));
  TEST_ASSERT_FALSE(core::isValidMac("AA-BB-CC-DD-EE-FF"));
  TEST_ASSERT_FALSE(core::isValidMac("AA:BB:CC:DD:EE:GG"));
  TEST_ASSERT_FALSE(core::isValidMac("AABB:CC:DD:EE:FF:"));
  TEST_ASSERT_FALSE(core::isValidMac("<b>:BB:CC:DD:EE:F"));
}

static void test_isValidDeviceName() {
  TEST_ASSERT_TRUE(core::isValidDeviceName("livingroom-pc"));
  TEST_ASSERT_FALSE(core::isValidDeviceName(""));
  TEST_ASSERT_FALSE(core::isValidDeviceName("a<b"));
  TEST_ASSERT_FALSE(core::isValidDeviceName("a>b"));
  TEST_ASSERT_FALSE(core::isValidDeviceName("a&b"));
  // a bare number always means a channel, so it can't be a device name
  TEST_ASSERT_FALSE(core::isValidDeviceName("3"));
  TEST_ASSERT_FALSE(core::isValidDeviceName("42"));
  TEST_ASSERT_TRUE(core::isValidDeviceName("pc3"));
  TEST_ASSERT_TRUE(core::isValidDeviceName("3pc"));
}

static void test_splitWords() {
  TEST_ASSERT_EQUAL(0, (int)core::splitWords("").size());
  TEST_ASSERT_EQUAL(0, (int)core::splitWords("   \t ").size());

  std::vector<std::string> w = core::splitWords("/chset  3 mode\tlatch ");
  TEST_ASSERT_EQUAL(4, (int)w.size());
  TEST_ASSERT_EQUAL_STRING("/chset", w[0].c_str());
  TEST_ASSERT_EQUAL_STRING("3", w[1].c_str());
  TEST_ASSERT_EQUAL_STRING("mode", w[2].c_str());
  TEST_ASSERT_EQUAL_STRING("latch", w[3].c_str());

  w = core::splitWords("/wol");
  TEST_ASSERT_EQUAL(1, (int)w.size());
  TEST_ASSERT_EQUAL_STRING("/wol", w[0].c_str());
}

static void test_parseScanRange_keeps_defaults_without_two_arguments() {
  int s = 1, e = 50;
  TEST_ASSERT_TRUE(core::parseScanRange("", s, e));
  TEST_ASSERT_EQUAL(1, s);
  TEST_ASSERT_EQUAL(50, e);

  TEST_ASSERT_TRUE(core::parseScanRange("  20  ", s, e));
  TEST_ASSERT_EQUAL(1, s);
  TEST_ASSERT_EQUAL(50, e);
}

static void test_parseScanRange_parses_two_arguments() {
  int s = 1, e = 50;
  TEST_ASSERT_TRUE(core::parseScanRange(" 100 254 ", s, e));
  TEST_ASSERT_EQUAL(100, s);
  TEST_ASSERT_EQUAL(254, e);

  TEST_ASSERT_TRUE(core::parseScanRange("7 7", s, e));
  TEST_ASSERT_EQUAL(7, s);
  TEST_ASSERT_EQUAL(7, e);
}

static bool scanRangeOk(const char *args) {
  int s = 1, e = 50;
  return core::parseScanRange(args, s, e);
}

static void test_parseScanRange_rejects_out_of_range() {
  TEST_ASSERT_FALSE(scanRangeOk("0 10"));
  TEST_ASSERT_FALSE(scanRangeOk("1 255"));
  TEST_ASSERT_FALSE(scanRangeOk("1 100000"));
  TEST_ASSERT_FALSE(scanRangeOk("50 10"));
  TEST_ASSERT_FALSE(scanRangeOk("abc def"));
  TEST_ASSERT_FALSE(scanRangeOk("-5 10"));
}

static void test_formatUptime() {
  TEST_ASSERT_EQUAL_STRING("Uptime: 0d 0h 0m 0s", core::formatUptime(0).c_str());
  TEST_ASSERT_EQUAL_STRING("Uptime: 0d 0h 0m 59s", core::formatUptime(59999).c_str());
  TEST_ASSERT_EQUAL_STRING("Uptime: 0d 1h 1m 1s", core::formatUptime(3661000UL).c_str());
  TEST_ASSERT_EQUAL_STRING("Uptime: 1d 0h 0m 0s", core::formatUptime(86400000UL).c_str());
  TEST_ASSERT_EQUAL_STRING("Uptime: 0d 10h 0m 0s", core::formatUptime(36000000UL).c_str());
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_htmlEscape_escapes_special_characters);
  RUN_TEST(test_htmlEscape_escapes_ampersand_of_existing_entity);
  RUN_TEST(test_htmlEscape_leaves_plain_text_alone);
  RUN_TEST(test_isValidMac_accepts_well_formed);
  RUN_TEST(test_isValidMac_rejects_malformed);
  RUN_TEST(test_isValidDeviceName);
  RUN_TEST(test_splitWords);
  RUN_TEST(test_parseScanRange_keeps_defaults_without_two_arguments);
  RUN_TEST(test_parseScanRange_parses_two_arguments);
  RUN_TEST(test_parseScanRange_rejects_out_of_range);
  RUN_TEST(test_formatUptime);
  return UNITY_END();
}
