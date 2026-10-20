#pragma once

#if defined(ESP8266)

#include <Arduino.h>

#include "core/kvtext.h"

// ESP8266 only. Stands in for the ESP32's Preferences (NVS) with the subset
// of its interface the device registry uses, so devices.cpp is shared.
//
// Each namespace is one text file on LittleFS, "/<namespace>.kv", in the
// format of core::encodeKv. begin() reads it into RAM, the get and put calls
// work on that copy, and end() writes it back in one go if anything changed:
// to a temporary file first, then renamed over the old one, so a power cut
// leaves either the old table or the new one.
class FilePrefs {
 public:
  bool begin(const char *name, bool readOnly = false);
  void end();

  int32_t getInt(const char *key, int32_t defaultValue = 0);
  size_t putInt(const char *key, int32_t value);
  String getString(const char *key, const String &defaultValue = String());
  size_t putString(const char *key, const String &value);
  bool remove(const char *key);

 private:
  String path_;
  bool open_ = false;
  bool readOnly_ = true;
  bool dirty_ = false;
  core::KvMap kv_;
};

typedef FilePrefs Preferences;

#endif
