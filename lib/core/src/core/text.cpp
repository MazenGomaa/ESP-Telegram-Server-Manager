#include "core/text.h"

#include <cctype>
#include <cstdlib>

namespace core {

std::string htmlEscape(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  for (char c : in) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      default: out += c;
    }
  }
  return out;
}

bool isValidMac(const std::string &mac) {
  if (mac.size() != 17) return false;
  for (size_t i = 0; i < 17; i++) {
    if (i % 3 == 2) {
      if (mac[i] != ':') return false;
    } else if (!isxdigit((unsigned char)mac[i])) {
      return false;
    }
  }
  return true;
}

bool isValidDeviceName(const std::string &name) {
  if (name.empty() || name.find_first_of("<>&") != std::string::npos) return false;
  return name.find_first_not_of("0123456789") != std::string::npos;
}

std::vector<std::string> splitWords(const std::string &text) {
  std::vector<std::string> words;
  const char *ws = " \t\r\n";
  size_t pos = text.find_first_not_of(ws);
  while (pos != std::string::npos) {
    size_t end = text.find_first_of(ws, pos);
    words.push_back(text.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
    pos = end == std::string::npos ? end : text.find_first_not_of(ws, end);
  }
  return words;
}

static std::string trimmed(const std::string &s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

bool parseScanRange(const std::string &args, int &startOctet, int &endOctet) {
  std::string a = trimmed(args);
  size_t space = a.find(' ');
  if (space != std::string::npos) {
    startOctet = (int)strtol(a.substr(0, space).c_str(), nullptr, 10);
    endOctet = (int)strtol(a.substr(space + 1).c_str(), nullptr, 10);
  }
  return startOctet >= 1 && endOctet <= 254 && startOctet <= endOctet;
}

}  // namespace core
