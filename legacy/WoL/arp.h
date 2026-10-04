#pragma once

#include <Arduino.h>
#include <IPAddress.h>

bool setupArp();
void arpSendRequest(const IPAddress &ip);
bool arpLookup(const IPAddress &ip, String &macOut);
