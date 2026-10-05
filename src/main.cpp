#include <Arduino.h>

#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#else
  #error "Unsupported board: this sketch supports ESP8266, ESP32 and ESP32-C3"
#endif

#include <WiFiUdp.h>
#include <WakeOnLan.h>

#include "secrets.h"
#include "config.h"
#include "globals.h"
#include "watchdog.h"
#include "telegram_bot.h"
#include "ota.h"
#include "commands.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "arp.h"
#include "channels_hw.h"
#include "scan.h"
#endif

unsigned long previousReset;
unsigned long lastWifiCheck = 0;
bool fastPolling = false;
unsigned long lastMessageAt = 0;

WiFiUDP UDP;
WakeOnLan WOL(UDP);

void setup() {
#if defined(ARDUINO_ARCH_ESP32)
  // First thing at boot: put every relay pin at its correct level, restoring
  // latched relays, before anything that can take time or fail.
  setupChannels();
#endif

  pinMode(ledPin, OUTPUT); // initialize digital ledPin as an output.
#if defined(ESP8266)
  pinMode(HWpin, OUTPUT);
  pinMode(PWpin, INPUT);
#endif
  delay(10);
  digitalWrite(ledPin, LOW); // initialize pin as off (active LOW)
#if defined(ESP8266)
  digitalWrite(HWpin, HIGH);
#endif

  initWatchdog();

  Serial.begin(115200);         // Start the Serial communication to send messages to the computer

  const char* ssid = SECRET_SSID;
  const char* password = SECRET_PASS;
  WiFi.begin(ssid, password);             // Connect to the network

  delay(1200);

  Serial.println();
  Serial.print("Connecting to ");
  Serial.print(ssid);

#if defined(ARDUINO_ARCH_ESP32)
  Serial.print(" (at boot, relay: ");
  Serial.print(bootRelaySnapshot());
  Serial.print(", sense: ");
  Serial.print(bootSenseSnapshot());
  Serial.print(")");
#endif

  // Wait for the Wi-Fi to connect, feeding the watchdog. A chip reset lets
  // relay pins float, so with no Wi-Fi the join is retried in place every
  // WIFI_RETRY_MS, and the chip is only restarted as a last resort after
  // WIFI_BOOT_RESTART_MS.
  unsigned long wifiWaitStart = millis();
  unsigned long lastWifiAttempt = wifiWaitStart;
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - wifiWaitStart > WIFI_BOOT_RESTART_MS) {
      Serial.println(" no Wi-Fi, restarting");
      ESP.restart();
    }
    if (millis() - lastWifiAttempt > WIFI_RETRY_MS) {
      lastWifiAttempt = millis();
      Serial.print(" retry ");
      WiFi.disconnect();
      delay(100);
      WiFi.begin(ssid, password);
    }
    delay(500);
    feedWatchdog();
    Serial.print('.');
  }
  Serial.println(" OK");
  Serial.print("\nWiFi connected. IP address:\t");
  Serial.println(WiFi.localIP());
  Serial.printf("Signal: %d dBm. Last reset reason: %d\n", WiFi.RSSI(),
#if defined(ARDUINO_ARCH_ESP32)
                (int)esp_reset_reason()
#else
                (int)ESP.getResetInfoPtr()->reason
#endif
  );

  WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());

  feedWatchdog();
  setupOTA();
  setupTelegramBot();

#if defined(ARDUINO_ARCH_ESP32)
  setupArp();
#endif

  digitalWrite(ledPin, HIGH); // turn the LED on
  armRunWatchdog();
  Serial.println("Setup done");
}

void loop() {
  handleOTA();
#if defined(ARDUINO_ARCH_ESP32)
  handleScan();
#endif

  TBMessage msg;
  // getNewMessage() also reconnects to Telegram when the connection has
  // dropped, and that blocks. Log it when it does, so a slow link is visible.
  unsigned long pollStart = millis();
  bool gotMessage = bot.getNewMessage(msg);
  if (millis() - pollStart > SLOW_CALL_MS) {
    Serial.printf("[slow] Telegram poll blocked for %lums, rssi=%d\n", millis() - pollStart, WiFi.RSSI());
  }
  feedWatchdog();
  if (gotMessage) {
    // Timing line for diagnosing slow replies: how old the message was when
    // it reached us (Telegram's timestamp vs. our NTP clock) and how long
    // the handler ran.
    unsigned long handleStart = millis();
    long age = (long)time(nullptr) - (long)msg.date;
    handleNewMessage(msg);
    Serial.printf("[msg] t=%lus age=%lds handled in %lums rssi=%d\n", handleStart / 1000, age,
                  millis() - handleStart, WiFi.RSSI());

    // The library fetches one message per poll. While the owner is actively
    // sending commands, poll quickly so a run of them doesn't queue up.
    if (!fastPolling) {
      fastPolling = true;
      bot.setUpdateTime(BOT_FAST_MTBS);
    }
    lastMessageAt = millis();
  } else if (fastPolling && millis() - lastMessageAt > BOT_FAST_WINDOW_MS) {
    fastPolling = false;
    bot.setUpdateTime(BOT_MTBS);
  }

  if (millis() - lastWifiCheck > 30000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi disconnected, attempting reconnect...");
      WiFi.reconnect();
    }
  }

  if (millis() - previousReset > RESET_TIME) {
    ESP.restart();
  }

  delay(10);

  feedWatchdog();  // watchdog timer feed in main loop
}
