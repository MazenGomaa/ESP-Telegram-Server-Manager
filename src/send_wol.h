#pragma once

#include <IPAddress.h>

// Works out the subnet broadcast address; call once Wi-Fi is up.
void setupWol(IPAddress localIp, IPAddress subnetMask);
void sendWOL(const char* mac);
