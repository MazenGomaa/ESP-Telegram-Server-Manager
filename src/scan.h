#pragma once

#include <Arduino.h>
#include <IPAddress.h>
#include <vector>

struct ScanEntry {
  IPAddress ip;
  String mac;
};

// Scans last-octet range [startOctet, endOctet] of the ESP's own /24 and
// returns what answered, in address order. The result replaces the previous
// one and is kept in RAM (see lastScan()) until the next scan or a restart.
const std::vector<ScanEntry> &scanNetwork(int startOctet, int endOctet);

// Entries of the most recent scanNetwork() call; empty if there was none.
const std::vector<ScanEntry> &lastScan();

bool findIPByMAC(const String &targetMac, String &ipOut);
