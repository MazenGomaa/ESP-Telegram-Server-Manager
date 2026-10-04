#include <unity.h>

#include <cstring>
#include <vector>

#include "core/stun.h"

void setUp() {}
void tearDown() {}

static const uint8_t TXID[core::STUN_TXID_SIZE] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};

// Builds a response header for TXID followed by the given attribute bytes.
static std::vector<uint8_t> response(const std::vector<uint8_t> &attrs, uint16_t type = 0x0101) {
  std::vector<uint8_t> p = {(uint8_t)(type >> 8), (uint8_t)(type & 0xFF),
                            (uint8_t)(attrs.size() >> 8), (uint8_t)(attrs.size() & 0xFF),
                            0x21, 0x12, 0xA4, 0x42};
  p.insert(p.end(), TXID, TXID + core::STUN_TXID_SIZE);
  p.insert(p.end(), attrs.begin(), attrs.end());
  return p;
}

// XOR-MAPPED-ADDRESS for 203.0.113.5: each byte XORed with the magic cookie.
static const std::vector<uint8_t> XOR_ATTR = {0x00, 0x20, 0x00, 0x08, 0x00, 0x01, 0x11, 0x2B,
                                              203 ^ 0x21, 0 ^ 0x12, 113 ^ 0xA4, 5 ^ 0x42};
// MAPPED-ADDRESS for 198.51.100.7, not XORed.
static const std::vector<uint8_t> PLAIN_ATTR = {0x00, 0x01, 0x00, 0x08, 0x00, 0x01, 0x30, 0x39,
                                                198, 51, 100, 7};

static bool parse(const std::vector<uint8_t> &p, std::string &ip) {
  return core::parseStunBindingResponse(p.data(), p.size(), TXID, ip);
}

static void test_request_layout() {
  uint8_t req[core::STUN_REQUEST_SIZE];
  core::buildStunBindingRequest(req, TXID);
  const uint8_t expectedHead[8] = {0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xA4, 0x42};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedHead, req, 8);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(TXID, req + 8, core::STUN_TXID_SIZE);
}

static void test_parses_xor_mapped_address() {
  std::string ip;
  TEST_ASSERT_TRUE(parse(response(XOR_ATTR), ip));
  TEST_ASSERT_EQUAL_STRING("203.0.113.5", ip.c_str());
}

static void test_falls_back_to_plain_mapped_address() {
  std::string ip;
  TEST_ASSERT_TRUE(parse(response(PLAIN_ATTR), ip));
  TEST_ASSERT_EQUAL_STRING("198.51.100.7", ip.c_str());
}

static void test_prefers_xor_over_plain_regardless_of_order() {
  std::vector<uint8_t> attrs = PLAIN_ATTR;
  attrs.insert(attrs.end(), XOR_ATTR.begin(), XOR_ATTR.end());
  std::string ip;
  TEST_ASSERT_TRUE(parse(response(attrs), ip));
  TEST_ASSERT_EQUAL_STRING("203.0.113.5", ip.c_str());
}

static void test_skips_unknown_attribute_with_padding() {
  // SOFTWARE (0x8022), 5 bytes of value, padded to 8.
  std::vector<uint8_t> attrs = {0x80, 0x22, 0x00, 0x05, 'a', 'b', 'c', 'd', 'e', 0, 0, 0};
  attrs.insert(attrs.end(), XOR_ATTR.begin(), XOR_ATTR.end());
  std::string ip;
  TEST_ASSERT_TRUE(parse(response(attrs), ip));
  TEST_ASSERT_EQUAL_STRING("203.0.113.5", ip.c_str());
}

static void test_ignores_ipv6_address() {
  std::vector<uint8_t> attrs = {0x00, 0x20, 0x00, 0x14, 0x00, 0x02, 0x11, 0x2B};
  attrs.insert(attrs.end(), 16, 0xAA);
  std::string ip;
  TEST_ASSERT_FALSE(parse(response(attrs), ip));
}

static void test_rejects_wrong_transaction_id() {
  std::vector<uint8_t> p = response(XOR_ATTR);
  p[19] ^= 0xFF;
  std::string ip;
  TEST_ASSERT_FALSE(parse(p, ip));
}

static void test_rejects_wrong_type_and_cookie() {
  std::string ip;
  TEST_ASSERT_FALSE(parse(response(XOR_ATTR, 0x0111), ip));  // error response
  TEST_ASSERT_FALSE(parse(response(XOR_ATTR, 0x0001), ip));  // a request

  std::vector<uint8_t> p = response(XOR_ATTR);
  p[4] = 0x00;
  TEST_ASSERT_FALSE(parse(p, ip));
}

static void test_rejects_truncated_packets() {
  std::vector<uint8_t> full = response(XOR_ATTR);
  std::string ip;
  for (size_t n = 0; n < full.size(); n++) {
    TEST_ASSERT_FALSE_MESSAGE(core::parseStunBindingResponse(full.data(), n, TXID, ip),
                              "accepted a truncated packet");
  }
  TEST_ASSERT_FALSE(core::parseStunBindingResponse(nullptr, 0, TXID, ip));
}

static void test_rejects_attribute_length_past_end() {
  std::vector<uint8_t> attrs = XOR_ATTR;
  attrs[3] = 0x40;  // claims 64 bytes of value, only 8 present
  std::string ip;
  TEST_ASSERT_FALSE(parse(response(attrs), ip));
}

static void test_rejects_http_reply() {
  const char *http = "HTTP/1.1 307 Temporary Redirect\r\nVia: 1.0 middlebox\r\n\r\n";
  std::string ip;
  TEST_ASSERT_FALSE(core::parseStunBindingResponse((const uint8_t *)http, strlen(http), TXID, ip));
}

static void test_empty_success_response_has_no_address() {
  std::string ip;
  TEST_ASSERT_FALSE(parse(response({}), ip));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_request_layout);
  RUN_TEST(test_parses_xor_mapped_address);
  RUN_TEST(test_falls_back_to_plain_mapped_address);
  RUN_TEST(test_prefers_xor_over_plain_regardless_of_order);
  RUN_TEST(test_skips_unknown_attribute_with_padding);
  RUN_TEST(test_ignores_ipv6_address);
  RUN_TEST(test_rejects_wrong_transaction_id);
  RUN_TEST(test_rejects_wrong_type_and_cookie);
  RUN_TEST(test_rejects_truncated_packets);
  RUN_TEST(test_rejects_attribute_length_past_end);
  RUN_TEST(test_rejects_http_reply);
  RUN_TEST(test_empty_success_response_has_no_address);
  return UNITY_END();
}
