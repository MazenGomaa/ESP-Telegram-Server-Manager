#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <WiFiUdp.h>

#include "core/stun.h"

#include "external_ip.h"
#include "watchdog.h"
#include "config.h"

// The external IP is learned with STUN: one small UDP exchange with a public
// server. No TLS (no certificate to expire, little memory), and unlike plain
// HTTP it can't be hijacked by an ISP's HTTP middlebox.

struct StunServer {
  const char *host;
  uint16_t port;
};

static const StunServer STUN_SERVERS[] = {
  {"stun.l.google.com", 19302},
  {"stun.cloudflare.com", 3478},
};

// One request to one server. Returns true and sets ipOut on a valid reply.
static bool queryStunServer(const StunServer &server, String &ipOut) {
  feedWatchdog();
  IPAddress serverIp;
  if (!WiFi.hostByName(server.host, serverIp)) {
    return false;
  }
  feedWatchdog();

  uint8_t txId[core::STUN_TXID_SIZE];
  for (size_t i = 0; i < core::STUN_TXID_SIZE; i++) {
    txId[i] = (uint8_t)random(256);
  }
  uint8_t request[core::STUN_REQUEST_SIZE];
  core::buildStunBindingRequest(request, txId);

  WiFiUDP udp;
  if (!udp.begin(STUN_LOCAL_PORT)) {
    return false;
  }

  bool found = false;
  if (udp.beginPacket(serverIp, server.port) &&
      udp.write(request, sizeof(request)) == sizeof(request) && udp.endPacket()) {
    unsigned long sentAt = millis();
    while (!found && millis() - sentAt < STUN_REPLY_TIMEOUT_MS) {
      int packetSize = udp.parsePacket();
      if (packetSize > 0) {
        uint8_t reply[128];
        int n = udp.read(reply, sizeof(reply));
        std::string ip;
        if (n > 0 && core::parseStunBindingResponse(reply, (size_t)n, txId, ip)) {
          ipOut = String(ip.c_str());
          found = true;
        }
      } else {
        delay(20);
      }
      feedWatchdog();
    }
  }

  udp.stop();
  return found;
}

String getExternalIP() {
  String ip;
  for (const StunServer &server : STUN_SERVERS) {
    if (queryStunServer(server, ip)) {
      return ip;
    }
  }
  return "Could not determine external IP (no STUN server replied)";
}
