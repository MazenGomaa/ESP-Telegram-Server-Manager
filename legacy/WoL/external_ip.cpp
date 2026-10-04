#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include "external_ip.h"
#include "watchdog.h"

String getExternalIP() {
  WiFiClient client;

  if (!client.connect("api.ipify.org", 80)) {
    return "Could not reach IP lookup service";
  }

  client.print(String("GET / HTTP/1.0\r\n") +
               "Host: api.ipify.org\r\n" +
               "User-Agent: ESP-WoL-Bot\r\n" +
               "Connection: close\r\n\r\n");

  unsigned long requestStart = millis();
  while (client.connected() && !client.available() && millis() - requestStart < 5000) {
    feedWatchdog();
    delay(10);
  }

  if (!client.available()) {
    client.stop();
    return "Could not reach IP lookup service";
  }

  bool headersEnded = false;
  String ip = "";
  unsigned long readStart = millis();
  while ((client.connected() || client.available()) && millis() - readStart < 5000) {
    if (client.available()) {
      String line = client.readStringUntil('\n');
      line.trim();
      if (!headersEnded) {
        if (line.length() == 0) headersEnded = true;
      } else {
        ip += line;
      }
    }
    feedWatchdog();
  }

  client.stop();

  ip.trim();
  if (ip.length() == 0) {
    return "Could not reach IP lookup service";
  }
  return ip;
}
