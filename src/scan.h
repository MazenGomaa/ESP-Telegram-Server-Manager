#pragma once

#include <Arduino.h>

String scanNetwork(int startOctet, int endOctet);
bool findIPByMAC(const String &targetMac, String &ipOut);
