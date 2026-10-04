#if defined(ARDUINO_ARCH_ESP32)

#include <WiFi.h>
#include <string.h>
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "lwip/tcpip.h"
#include "lwip/etharp.h"

#include "arp.h"

static struct netif *arpNetif = nullptr;

bool setupArp() {
  esp_netif_t *espNetif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (espNetif == nullptr) {
    return false;
  }
  arpNetif = (struct netif *)esp_netif_get_netif_impl(espNetif);
  return arpNetif != nullptr;
}

void arpSendRequest(const IPAddress &ip) {
  if (arpNetif == nullptr) return;

  ip4_addr_t targetIp;
  targetIp.addr = (uint32_t)ip;

  LOCK_TCPIP_CORE();
  etharp_request(arpNetif, &targetIp);
  UNLOCK_TCPIP_CORE();
}

bool arpLookup(const IPAddress &ip, String &macOut) {
  if (arpNetif == nullptr) return false;

  ip4_addr_t targetIp;
  targetIp.addr = (uint32_t)ip;

  const ip4_addr_t *ipaddrRet;
  struct eth_addr *ethRet;
  uint8_t macBytes[6];
  bool found = false;

  LOCK_TCPIP_CORE();
  int findStatus = etharp_find_addr(arpNetif, &targetIp, &ethRet, &ipaddrRet);
  if (findStatus >= 0) {
    memcpy(macBytes, ethRet->addr, 6);
    found = true;
  }
  UNLOCK_TCPIP_CORE();

  if (!found) {
    return false;
  }

  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
           macBytes[0], macBytes[1], macBytes[2],
           macBytes[3], macBytes[4], macBytes[5]);
  macOut = String(buf);
  return true;
}

#endif
