#if defined(ARDUINO_ARCH_ESP32)

#include <Preferences.h>

#include "devices.h"
#include "config.h"

static Preferences prefs;

bool saveDevice(const String &name, const String &ip, const String &mac) {
  prefs.begin("devices", false);
  int count = prefs.getInt("count", 0);

  int existingSlot = -1;
  for (int i = 0; i < count; i++) {
    String key = "dev" + String(i) + "_name";
    if (prefs.getString(key.c_str(), "") == name) {
      existingSlot = i;
      break;
    }
  }

  int slot;
  if (existingSlot >= 0) {
    slot = existingSlot;
  } else {
    if (count >= MAX_DEVICES) {
      prefs.end();
      return false;
    }
    slot = count;
    count++;
    prefs.putInt("count", count);
  }

  prefs.putString(("dev" + String(slot) + "_name").c_str(), name);
  prefs.putString(("dev" + String(slot) + "_ip").c_str(), ip);
  prefs.putString(("dev" + String(slot) + "_mac").c_str(), mac);

  prefs.end();
  return true;
}

bool removeDevice(const String &name) {
  prefs.begin("devices", false);
  int count = prefs.getInt("count", 0);

  int slot = -1;
  for (int i = 0; i < count; i++) {
    String key = "dev" + String(i) + "_name";
    if (prefs.getString(key.c_str(), "") == name) {
      slot = i;
      break;
    }
  }

  if (slot < 0) {
    prefs.end();
    return false;
  }

  for (int i = slot; i < count - 1; i++) {
    String nextName = prefs.getString(("dev" + String(i + 1) + "_name").c_str(), "");
    String nextIp = prefs.getString(("dev" + String(i + 1) + "_ip").c_str(), "");
    String nextMac = prefs.getString(("dev" + String(i + 1) + "_mac").c_str(), "");
    prefs.putString(("dev" + String(i) + "_name").c_str(), nextName);
    prefs.putString(("dev" + String(i) + "_ip").c_str(), nextIp);
    prefs.putString(("dev" + String(i) + "_mac").c_str(), nextMac);
  }

  int lastSlot = count - 1;
  prefs.remove(("dev" + String(lastSlot) + "_name").c_str());
  prefs.remove(("dev" + String(lastSlot) + "_ip").c_str());
  prefs.remove(("dev" + String(lastSlot) + "_mac").c_str());

  prefs.putInt("count", count - 1);

  String selected = prefs.getString("selected", "");
  if (selected == name) {
    prefs.putString("selected", "");
  }

  prefs.end();
  return true;
}

bool selectDevice(const String &name) {
  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  bool exists = false;
  for (int i = 0; i < count; i++) {
    if (prefs.getString(("dev" + String(i) + "_name").c_str(), "") == name) {
      exists = true;
      break;
    }
  }
  prefs.end();

  if (!exists) return false;

  prefs.begin("devices", false);
  prefs.putString("selected", name);
  prefs.end();
  return true;
}

String getSelectedDeviceName() {
  prefs.begin("devices", true);
  String selected = prefs.getString("selected", "");
  prefs.end();
  return selected;
}

bool getSelectedDeviceIP(String &ipOut) {
  String name = getSelectedDeviceName();
  if (name == "") return false;

  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  bool found = false;
  for (int i = 0; i < count; i++) {
    if (prefs.getString(("dev" + String(i) + "_name").c_str(), "") == name) {
      ipOut = prefs.getString(("dev" + String(i) + "_ip").c_str(), "");
      found = true;
      break;
    }
  }
  prefs.end();
  return found;
}

bool getSelectedDeviceMAC(String &macOut) {
  String name = getSelectedDeviceName();
  if (name == "") return false;

  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  bool found = false;
  for (int i = 0; i < count; i++) {
    if (prefs.getString(("dev" + String(i) + "_name").c_str(), "") == name) {
      macOut = prefs.getString(("dev" + String(i) + "_mac").c_str(), "");
      found = true;
      break;
    }
  }
  prefs.end();
  return found;
}

String listDevices() {
  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  String selected = prefs.getString("selected", "");

  if (count == 0) {
    prefs.end();
    return "No saved devices.";
  }

  String result = "";
  for (int i = 0; i < count; i++) {
    String name = prefs.getString(("dev" + String(i) + "_name").c_str(), "");
    String ip = prefs.getString(("dev" + String(i) + "_ip").c_str(), "");
    String mac = prefs.getString(("dev" + String(i) + "_mac").c_str(), "");
    result += name;
    if (name == selected) result += " (selected)";
    result += ": " + ip + " / " + mac + "\n";
  }
  prefs.end();
  return result;
}

#endif
