#if defined(ESP8266)

#include <LittleFS.h>

#include "file_prefs.h"

// Mounted on first use. LittleFS formats the area itself if it holds no
// valid file system, which is the case on a board's first boot.
static bool mountFs() {
  static bool mounted = false;
  if (!mounted) mounted = LittleFS.begin();
  return mounted;
}

static bool readFile(const String &path, std::string &out) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  out.clear();
  out.reserve(f.size());
  char buf[128];
  while (f.available()) {
    size_t n = f.read((uint8_t *)buf, sizeof(buf));
    if (n == 0) break;
    out.append(buf, n);
  }
  f.close();
  return true;
}

bool FilePrefs::begin(const char *name, bool readOnly) {
  if (open_) end();
  path_ = String("/") + name + ".kv";
  readOnly_ = readOnly;
  dirty_ = false;
  kv_.clear();
  if (!mountFs()) return false;

  std::string text;
  // A ".tmp" left over by a cut-off write is ignored: it may be incomplete,
  // and the ".kv" file it was meant to replace is still the last whole table.
  if (readFile(path_, text)) kv_ = core::decodeKv(text);
  open_ = true;
  return true;
}

void FilePrefs::end() {
  if (open_ && dirty_ && !readOnly_) {
    String tmp = path_ + ".tmp";
    std::string text = core::encodeKv(kv_);
    File f = LittleFS.open(tmp, "w");
    if (f) {
      bool ok = f.write((const uint8_t *)text.data(), text.size()) == text.size();
      f.close();
      // LittleFS replaces the target of a rename atomically.
      if (ok) LittleFS.rename(tmp, path_);
    }
  }
  open_ = false;
  dirty_ = false;
  kv_.clear();
}

int32_t FilePrefs::getInt(const char *key, int32_t defaultValue) {
  auto it = kv_.find(key);
  if (it == kv_.end() || it->second.empty()) return defaultValue;
  return (int32_t)strtol(it->second.c_str(), nullptr, 10);
}

size_t FilePrefs::putInt(const char *key, int32_t value) {
  if (!open_ || readOnly_) return 0;
  std::string v = std::to_string((long)value);
  std::string &slot = kv_[key];
  if (slot != v) {
    slot = v;
    dirty_ = true;
  }
  return sizeof(value);
}

String FilePrefs::getString(const char *key, const String &defaultValue) {
  auto it = kv_.find(key);
  if (it == kv_.end()) return defaultValue;
  return String(it->second.c_str());
}

size_t FilePrefs::putString(const char *key, const String &value) {
  if (!open_ || readOnly_) return 0;
  std::string v = value.c_str();
  std::string &slot = kv_[key];
  if (slot != v) {
    slot = v;
    dirty_ = true;
  }
  return value.length();
}

bool FilePrefs::remove(const char *key) {
  if (!open_ || readOnly_) return false;
  if (kv_.erase(key) == 0) return false;
  dirty_ = true;
  return true;
}

#endif
