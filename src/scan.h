#pragma once

#include <Arduino.h>
#include <IPAddress.h>
#include <functional>
#include <vector>

// ARP scan of the ESP's own /24 that runs as a job: startScan() only sets it
// up, and handleScan(), called from loop(), sends one request at a time and
// collects the answers. Nothing here blocks loop(). Telegram is not polled
// while a scan runs (see updatePollPause() in main.cpp).

struct ScanEntry {
  IPAddress ip;
  String mac;
};

// Called once, from handleScan(), when a scan ends, with everything that
// answered, in address order.
typedef std::function<void(const std::vector<ScanEntry> &found)> ScanDone;

// Starts a scan of last-octet range [startOctet, endOctet]. Returns false,
// without starting anything, if a scan is already running.
bool startScan(int startOctet, int endOctet, ScanDone onDone);

// Advances the running scan, if any. Call on every pass of loop().
void handleScan();

bool scanRunning();

// How long a scan of this range takes, in whole seconds, rounded up.
unsigned long scanSeconds(int startOctet, int endOctet);

// Entries of the most recent scan; empty if there was none. Kept in RAM only,
// so a restart clears it.
const std::vector<ScanEntry> &lastScan();
