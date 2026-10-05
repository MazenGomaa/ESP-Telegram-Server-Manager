#if defined(ARDUINO_ARCH_ESP32)

#include <WiFi.h>
#include <algorithm>
#include <functional>
#include <vector>

#include "scan.h"
#include "arp.h"
#include "watchdog.h"
#include "config.h"

// Asks for every address in [startOctet, endOctet] of the ESP's own /24, one
// request every ARP_REQUEST_GAP_MS, and looks for each answer until
// ARP_REPLY_WAIT_MS after its request. onFound is called as answers arrive
// (so not strictly in address order) and returns true to keep scanning,
// false to stop early.
//
// Bounded: it ends ARP_REPLY_WAIT_MS after the last request at the latest.
static void pacedArpScan(int startOctet, int endOctet, std::function<bool(const IPAddress&, const String&)> onFound) {
  IPAddress myIP = WiFi.localIP();
  const int count = endOctet - startOctet + 1;
  if (count <= 0) return;

  std::vector<unsigned long> sentAt(count, 0);
  std::vector<bool> done(count, false);
  int next = 0;
  unsigned long lastSend = 0;

  while (true) {
    unsigned long now = millis();
    if (next < count && (next == 0 || now - lastSend >= ARP_REQUEST_GAP_MS)) {
      if (startOctet + next == myIP[3]) {
        done[next] = true;  // never ask for our own address
      } else {
        arpSendRequest(IPAddress(myIP[0], myIP[1], myIP[2], startOctet + next));
        sentAt[next] = now;
        lastSend = now;
      }
      next++;
    }

    bool waiting = next < count;
    for (int i = 0; i < next; i++) {
      if (done[i]) continue;
      if (millis() - sentAt[i] > ARP_REPLY_WAIT_MS) {
        done[i] = true;
        continue;
      }
      waiting = true;
      IPAddress targetIP(myIP[0], myIP[1], myIP[2], startOctet + i);
      String mac;
      if (arpLookup(targetIP, mac)) {
        done[i] = true;
        if (!onFound(targetIP, mac)) return;
      }
    }
    if (!waiting) break;

    feedWatchdog();
    delay(5);
  }
}

static std::vector<ScanEntry> lastResults;

const std::vector<ScanEntry> &scanNetwork(int startOctet, int endOctet) {
  lastResults.clear();

  pacedArpScan(startOctet, endOctet, [&](const IPAddress &ip, const String &mac) {
    lastResults.push_back({ip, mac});
    return true;
  });

  // Answers arrive out of order; present them by address.
  std::sort(lastResults.begin(), lastResults.end(),
            [](const ScanEntry &a, const ScanEntry &b) { return a.ip[3] < b.ip[3]; });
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
  pacedArpScan(1, 254, [&](const IPAddress &ip, const String &mac) {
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
