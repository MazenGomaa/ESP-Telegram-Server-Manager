#include "core/stun.h"

#include <cstring>

namespace core {

static const uint8_t MAGIC_COOKIE[4] = {0x21, 0x12, 0xA4, 0x42};

static const uint16_t TYPE_BINDING_REQUEST = 0x0001;
static const uint16_t TYPE_BINDING_SUCCESS = 0x0101;
static const uint16_t ATTR_MAPPED_ADDRESS = 0x0001;
static const uint16_t ATTR_XOR_MAPPED_ADDRESS = 0x0020;
static const uint8_t FAMILY_IPV4 = 0x01;

static const size_t HEADER_SIZE = 20;

static uint16_t readU16(const uint8_t *p) {
  return (uint16_t)((p[0] << 8) | p[1]);
}

void buildStunBindingRequest(uint8_t out[STUN_REQUEST_SIZE], const uint8_t txId[STUN_TXID_SIZE]) {
  out[0] = (uint8_t)(TYPE_BINDING_REQUEST >> 8);
  out[1] = (uint8_t)(TYPE_BINDING_REQUEST & 0xFF);
  out[2] = 0;  // message length: no attributes
  out[3] = 0;
  memcpy(out + 4, MAGIC_COOKIE, 4);
  memcpy(out + 8, txId, STUN_TXID_SIZE);
}

static std::string formatIPv4(const uint8_t a[4]) {
  return std::to_string(a[0]) + "." + std::to_string(a[1]) + "." + std::to_string(a[2]) + "." +
         std::to_string(a[3]);
}

bool parseStunBindingResponse(const uint8_t *data, size_t len, const uint8_t txId[STUN_TXID_SIZE],
                              std::string &ipOut) {
  if (data == nullptr || len < HEADER_SIZE) return false;
  if (readU16(data) != TYPE_BINDING_SUCCESS) return false;
  if (memcmp(data + 4, MAGIC_COOKIE, 4) != 0) return false;
  if (memcmp(data + 8, txId, STUN_TXID_SIZE) != 0) return false;

  size_t bodyLen = readU16(data + 2);
  if (bodyLen > len - HEADER_SIZE) return false;
  size_t end = HEADER_SIZE + bodyLen;

  bool haveFallback = false;
  uint8_t fallback[4];

  size_t pos = HEADER_SIZE;
  while (pos + 4 <= end) {
    uint16_t attrType = readU16(data + pos);
    size_t attrLen = readU16(data + pos + 2);
    size_t valuePos = pos + 4;
    if (attrLen > end - valuePos) return false;

    // Address attributes: reserved(1) family(1) port(2) address(4 for IPv4)
    if ((attrType == ATTR_XOR_MAPPED_ADDRESS || attrType == ATTR_MAPPED_ADDRESS) && attrLen >= 8 &&
        data[valuePos + 1] == FAMILY_IPV4) {
      uint8_t addr[4];
      memcpy(addr, data + valuePos + 4, 4);
      if (attrType == ATTR_XOR_MAPPED_ADDRESS) {
        for (int i = 0; i < 4; i++) addr[i] ^= MAGIC_COOKIE[i];
        ipOut = formatIPv4(addr);
        return true;
      }
      memcpy(fallback, addr, 4);
      haveFallback = true;
    }

    // Attribute values are padded to a multiple of 4 bytes.
    pos = valuePos + ((attrLen + 3) & ~(size_t)3);
  }

  if (haveFallback) {
    ipOut = formatIPv4(fallback);
    return true;
  }
  return false;
}

}  // namespace core
