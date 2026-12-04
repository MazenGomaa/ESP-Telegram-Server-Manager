#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <WiFiUdp.h>
#include <WakeOnLan.h>

#include "send_wol.h"
#include "config.h"

static WiFiUDP UDP;
static WakeOnLan WOL(UDP);

void setupWol(IPAddress localIp, IPAddress subnetMask) {
  WOL.calculateBroadcastAddress(localIp, subnetMask);
}

void sendWOL(const char* mac) {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(mac); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}
