#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <ArduinoOTA.h>

#include "ota.h"
#include "watchdog.h"
#include "telegram_bot.h"
#include "secrets.h"
#include "config.h"

static bool otaActive = false;
static unsigned long otaWindowEnd = 0;

void setupOTA() {
  ArduinoOTA.setHostname("WoL-Bot");
  ArduinoOTA.onStart([]() {
    feedWatchdog();
    bot.sendTo(MY_ID, "OTA update starting...");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    feedWatchdog();
  });
  ArduinoOTA.onEnd([]() {
    bot.sendTo(MY_ID, "OTA update complete, rebooting...");
  });
  ArduinoOTA.onError([](ota_error_t error) {
    bot.sendTo(MY_ID, "OTA update failed (error " + String(error) + ")");
  });
  ArduinoOTA.begin();
}

void handleOTA() {
  if (otaActive) {
    ArduinoOTA.handle();
    if (millis() > otaWindowEnd) {
      otaActive = false;
    }
  }
}

void triggerOTA() {
  otaActive = true;
  otaWindowEnd = millis() + OTA_WINDOW_MS;
}
