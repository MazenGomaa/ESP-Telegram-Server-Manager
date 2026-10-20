#pragma once

#include <map>
#include <string>

// A key/value table saved as text, one "key=value" line per entry. The
// ESP8266 keeps its device registry this way, in a file, where the ESP32 uses
// NVS.
//
// Backslash, newline, carriage return and "=" are escaped in both keys and
// values, so any string survives a round trip. Lines that don't parse are
// skipped rather than failing the whole table.

namespace core {

typedef std::map<std::string, std::string> KvMap;

std::string encodeKv(const KvMap &kv);
KvMap decodeKv(const std::string &text);

}  // namespace core
