#if defined(ARDUINO_ARCH_ESP32)

#include <WiFi.h>
#include <functional>

#include "scan.h"
#include "arp.h"
#include "watchdog.h"
#include "config.h"

static void batchedArpScan(int startOctet, int endOctet, std::function<void(const IPAddress&, const String&)> onFound) {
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
      if (arpLookup(targetIP, mac)) {
        onFound(targetIP, mac);
      }
      feedWatchdog();
    }
  }
}

String scanNetwork(int startOctet, int endOctet) {
  String result = "";
  int foundCount = 0;

  batchedArpScan(startOctet, endOctet, [&](const IPAddress &ip, const String &mac) {
    result += ip.toString() + " -> " + mac + "\n";
    foundCount++;
  });

  if (foundCount == 0) {
    return "No devices found.";
  }
  return result;
}

bool findIPByMAC(const String &targetMac, String &ipOut) {
  String upperTarget = targetMac;
  upperTarget.toUpperCase();
  bool found = false;

  batchedArpScan(1, 50, [&](const IPAddress &ip, const String &mac) {
    if (found) return;
    String upperMac = mac;
    upperMac.toUpperCase();
    if (upperMac == upperTarget) {
      ipOut = ip.toString();
      found = true;
    }
  });

  return found;
}

#endif
