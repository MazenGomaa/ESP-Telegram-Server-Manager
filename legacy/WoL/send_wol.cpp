#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <WakeOnLan.h>

#include "send_wol.h"
#include "globals.h"
#include "config.h"

void sendWOL(const char* mac) {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(mac); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}
