#include "core/kvtext.h"

namespace core {

static void appendEscaped(std::string &out, const std::string &s) {
  for (char c : s) {
    switch (c) {
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '=': out += "\\="; break;
      default: out += c;
    }
  }
}

// Unescapes s, stopping at the first unescaped '=' when stopAtEquals is set.
// Returns false on a dangling or unknown escape. `used` is how many characters
// of s were consumed (not counting the '=').
static bool unescape(const std::string &s, bool stopAtEquals, std::string &out, size_t &used) {
  out.clear();
  size_t i = 0;
  while (i < s.size()) {
    char c = s[i];
    if (c == '=' && stopAtEquals) break;
    if (c != '\\') {
      out += c;
      i++;
      continue;
    }
    if (i + 1 >= s.size()) return false;
    char e = s[i + 1];
    if (e == '\\') out += '\\';
    else if (e == 'n') out += '\n';
    else if (e == 'r') out += '\r';
    else if (e == '=') out += '=';
    else return false;
    i += 2;
  }
  used = i;
  return true;
}

std::string encodeKv(const KvMap &kv) {
  std::string out;
  for (const auto &entry : kv) {
    appendEscaped(out, entry.first);
    out += '=';
    appendEscaped(out, entry.second);
    out += '\n';
  }
  return out;
}

KvMap decodeKv(const std::string &text) {
  KvMap kv;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    start = end + 1;

    std::string key, value;
    size_t used = 0;
    if (!unescape(line, true, key, used)) continue;
    if (used >= line.size() || key.empty()) continue;  // no '=', or no key
    size_t valueUsed = 0;
    if (!unescape(line.substr(used + 1), false, value, valueUsed)) continue;
    kv[key] = value;
  }
  return kv;
}

}  // namespace core
