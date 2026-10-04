#pragma once

#include <Arduino.h>

bool saveDevice(const String &name, const String &ip, const String &mac);
bool removeDevice(const String &name);
bool selectDevice(const String &name);
String getSelectedDeviceName();
bool getSelectedDeviceIP(String &ipOut);
bool getSelectedDeviceMAC(String &macOut);
String listDevices();
