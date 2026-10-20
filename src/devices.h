#pragma once

#include <Arduino.h>

bool saveDevice(const String &name, const String &ip, const String &mac);
bool removeDevice(const String &name);
bool selectDevice(const String &name);
String getSelectedDeviceName();
bool getSelectedDeviceIP(String &ipOut);
bool getSelectedDeviceMAC(String &macOut);
String listDevices();

// Channel binding: a device can carry the number of the power channel
// it is wired to (1 to CHANNEL_COUNT). 0 means not bound.
enum BindResult { BIND_OK, BIND_NO_DEVICE, BIND_CHANNEL_TAKEN };
bool deviceExists(const String &name);
String getDeviceNameByMac(const String &mac);  // "" if no saved device has that MAC
BindResult bindDevice(const String &name, int channel, String &takenByOut);
bool unbindDevice(const String &name);        // false if there is no such device
int getDeviceChannel(const String &name);     // -1 no such device, 0 not bound
String getChannelDeviceName(int channel);     // "" if no device is bound to it
