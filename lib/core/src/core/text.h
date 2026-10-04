#pragma once

#include <string>
#include <vector>

namespace core {

// Bot messages are parsed as HTML, so free-form user text must be escaped
// before being echoed back or Telegram rejects the whole message.
std::string htmlEscape(const std::string &in);

// Exactly AA:BB:CC:DD:EE:FF, either case.
bool isValidMac(const std::string &mac);

// Non-empty, free of the characters HTML parse mode treats specially, and
// not purely digits (a bare number always means a channel).
bool isValidDeviceName(const std::string &name);

// Splits on runs of spaces/tabs/newlines. No empty words are returned.
std::vector<std::string> splitWords(const std::string &text);

// Parses the arguments of "/scan [start] [end]" (last-octet range).
// With fewer than two arguments the values passed in are kept. Returns false
// if the resulting range is not within 1..254 or start is above end.
bool parseScanRange(const std::string &args, int &startOctet, int &endOctet);

}  // namespace core
