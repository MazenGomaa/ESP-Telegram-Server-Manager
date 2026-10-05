#if defined(ARDUINO_ARCH_ESP32)

#include <WiFi.h>
#include <functional>

#include "scan.h"
#include "arp.h"
#include "watchdog.h"
#include "config.h"

// onFound returns true to keep scanning, false to stop early.
static void batchedArpScan(int startOctet, int endOctet, std::function<bool(const IPAddress&, const String&)> onFound) {
  IPAddress myIP = WiFi.localIP();

  for (int batchStart = startOctet; batchStart <= endOctet; batchStart += SCAN_BATCH_SIZE) {
    int batchEnd = min(batchStart + SCAN_BATCH_SIZE - 1, endOctet);

    for (int octet = batchStart; octet <= batchEnd; octet++) {
      IPAddress targetIP(myIP[0], myIP[1], myIP[2], octet);
      arpSendRequest(targetIP);
      feedWatchdog();
    }

    delay(ARP_WAIT_MS);
    feedWatchdog();

    for (int octet = batchStart; octet <= batchEnd; octet++) {
      IPAddress targetIP(myIP[0], myIP[1], myIP[2], octet);
      String mac;
      feedWatchdog();
      if (arpLookup(targetIP, mac) && !onFound(targetIP, mac)) {
        return;
      }
    }
  }
}

static std::vector<ScanEntry> lastResults;

const std::vector<ScanEntry> &scanNetwork(int startOctet, int endOctet) {
  lastResults.clear();

  batchedArpScan(startOctet, endOctet, [&](const IPAddress &ip, const String &mac) {
    lastResults.push_back({ip, mac});
    return true;
  });

  return lastResults;
}

const std::vector<ScanEntry> &lastScan() {
  return lastResults;
}

bool findIPByMAC(const String &targetMac, String &ipOut) {
  String upperTarget = targetMac;
  upperTarget.toUpperCase();
  bool found = false;

  // Whole /24, since DHCP pools often sit above .50; stops at the first match.
  batchedArpScan(1, 254, [&](const IPAddress &ip, const String &mac) {
    String upperMac = mac;
    upperMac.toUpperCase();
    if (upperMac == upperTarget) {
      ipOut = ip.toString();
      found = true;
      return false;
    }
    return true;
  });

  return found;
}

#endif
