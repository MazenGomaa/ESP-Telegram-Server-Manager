#pragma once

#include <Arduino.h>
#include <IPAddress.h>
#include <functional>
#include <vector>

// ESP32/C3 only. ARP scan of the ESP's own /24 that runs in the background:
// startScan() only sets it up, and handleScan(), called from loop(), sends
// one request at a time and collects the answers. Nothing here blocks, so
// the bot keeps answering while a scan runs.

struct ScanEntry {
  IPAddress ip;
  String mac;
};

// Called once, from handleScan(), when a scan ends.
//   found: everything that answered, in address order
//   match: the entry whose MAC equals the stopAtMac given to startScan(), or
//          nullptr if there was none (or no stopAtMac)
typedef std::function<void(const std::vector<ScanEntry> &found, const ScanEntry *match)> ScanDone;

// Starts a scan of last-octet range [startOctet, endOctet]. If stopAtMac is
// not empty the scan ends as soon as a host with that MAC answers. Returns
// false, without starting anything, if a scan is already running.
bool startScan(int startOctet, int endOctet, const String &stopAtMac, ScanDone onDone);

// Advances the running scan, if any. Call on every pass of loop().
void handleScan();

bool scanRunning();

// How long a scan of this range takes, in whole seconds, rounded up.
unsigned long scanSeconds(int startOctet, int endOctet);

// Entries of the most recent full scan (one started with an empty
// stopAtMac); empty if there was none. Kept in RAM only.
const std::vector<ScanEntry> &lastScan();
