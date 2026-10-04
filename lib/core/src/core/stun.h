#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Minimal STUN (RFC 5389) client logic: just enough to ask a public STUN
// server "what address do you see me as?". One small UDP exchange, no TLS.

namespace core {

const size_t STUN_REQUEST_SIZE = 20;
const size_t STUN_TXID_SIZE = 12;

// Writes a Binding Request with the given transaction ID into out.
void buildStunBindingRequest(uint8_t out[STUN_REQUEST_SIZE], const uint8_t txId[STUN_TXID_SIZE]);

// Parses a Binding Success Response. Returns true and sets ipOut to the
// dotted-quad IPv4 address the server saw, if the packet is well formed,
// answers the given transaction ID, and carries an IPv4 mapped address.
// Any malformed, truncated or unrelated packet returns false.
bool parseStunBindingResponse(const uint8_t *data, size_t len, const uint8_t txId[STUN_TXID_SIZE],
                              std::string &ipOut);

}  // namespace core
