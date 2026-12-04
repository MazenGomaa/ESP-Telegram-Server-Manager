#include <Arduino.h>

#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#else
  #error "Unsupported board: this sketch supports ESP8266, ESP32 and ESP32-C3"
#endif

#include "secrets.h"
#include "config.h"
#include "watchdog.h"
#include "telegram_bot.h"
#include "ota.h"
#include "send_wol.h"
#include "commands.h"
#include "channels_hw.h"
#include "arp.h"
#include "scan.h"
#include "core/msgage.h"
#include "core/pollpause.h"

static unsigned long lastWifiCheck = 0;
static bool fastPolling = false;
static unsigned long lastMessageAt = 0;

void setup() {
  // First thing at boot: put every relay pin at its correct level, restoring
  // supply relays to their saved state, before anything that can take time
  // or fail.
  setupChannels();

  pinMode(ledPin, OUTPUT); // initialize digital ledPin as an output.
  delay(10);
  digitalWrite(ledPin, LOW); // initialize pin as off (active LOW)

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

  setupWol(WiFi.localIP(), WiFi.subnetMask());

  feedWatchdog();
  setupOTA();
  setupTelegramBot();

  if (!setupArp()) Serial.println("ARP: no network interface found; /scan and /add will not work");

  digitalWrite(ledPin, HIGH); // turn the LED on
  armRunWatchdog();
  Serial.printf("Setup done. Free heap: %u bytes\n", (unsigned)ESP.getFreeHeap());
}

// Telegram is not polled while a scan runs. The scan's result is sent from
// the background, and on ESP8266 a TLS write fails while a poll reply sits
// unread on the connection, so the list was lost whenever one had just
// arrived (see docs/platform-notes.md). With polling paused, only replies
// already on their way arrive, and loop() keeps reading them. The pause
// lasts POLL_RESUME_DELAY_MS past the end of the scan, so the answer to the
// list is read before polling resumes; otherwise the library would see a
// long silence and reconnect. Commands sent during the pause are discarded.
static core::PollPause pollPause;
static unsigned long scanLastSeenAt = 0;
static unsigned long pauseStartedAt = 0;

static void updatePollPause() {
  if (scanRunning()) {
    if (!pollPause.active()) {
      pollPause.begin((long)time(nullptr));
      bot.setUpdateTime(BOT_PAUSED_MTBS);
      pauseStartedAt = millis();
      Serial.printf("[scan] t=%lus polling paused\n", millis() / 1000);
    }
    scanLastSeenAt = millis();
  } else if (pollPause.active() && millis() - scanLastSeenAt > POLL_RESUME_DELAY_MS) {
    pollPause.end((long)time(nullptr));
    bot.setUpdateTime(fastPolling ? BOT_FAST_MTBS : BOT_MTBS);
    Serial.printf("[scan] t=%lus polling resumed after %lums\n", millis() / 1000, millis() - pauseStartedAt);
  }
}

void loop() {
  handleOTA();
  handleScan();
  updatePollPause();

  TBMessage msg;
  // getNewMessage() also reconnects to Telegram when the connection has
  // dropped, and that blocks. Log it when it does, so a slow link is visible.
  unsigned long pollStart = millis();
  bool gotMessage = bot.getNewMessage(msg);
  if (millis() - pollStart > SLOW_CALL_MS) {
    Serial.printf("[slow] Telegram poll blocked for %lums, rssi=%d\n", millis() - pollStart, WiFi.RSSI());
  }
  feedWatchdog();
  if (gotMessage && pollPause.discards(msg.date)) {
    Serial.printf("[msg] t=%lus %.12s discarded: sent during a scan\n", millis() / 1000, msg.text.c_str());
  } else if (gotMessage) {
    // Timing line for diagnosing slow replies: how old the message was when
    // it reached us (Telegram's timestamp vs. our NTP clock) and how long
    // the handler ran.
    unsigned long handleStart = millis();
    long now = (long)time(nullptr);
    long age = now - (long)msg.date;
    // A command queued during an outage is not run late (see core/msgage.h).
    if (core::isStale(now, (long)msg.date, MAX_MESSAGE_AGE_S)) {
      refuseStaleMessage(msg, age);
      Serial.printf("[msg] t=%lus %.12s age=%lds refused: too old\n", handleStart / 1000, msg.text.c_str(), age);
    } else {
      handleNewMessage(msg);
      Serial.printf("[msg] t=%lus %.12s age=%lds handled in %lums rssi=%d\n", handleStart / 1000, msg.text.c_str(), age,
                    millis() - handleStart, WiFi.RSSI());
    }

    // The library fetches one message per poll. While the owner is actively
    // sending commands, poll quickly so a run of them doesn't queue up.
    // During a scan pause the rate is restored when the pause ends.
    if (!fastPolling) {
      fastPolling = true;
      if (!pollPause.active()) bot.setUpdateTime(BOT_FAST_MTBS);
    }
    lastMessageAt = millis();
  } else if (fastPolling && millis() - lastMessageAt > BOT_FAST_WINDOW_MS) {
    fastPolling = false;
    if (!pollPause.active()) bot.setUpdateTime(BOT_MTBS);
  }

  if (millis() - lastWifiCheck > 30000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi disconnected, attempting reconnect...");
      WiFi.reconnect();
    }
  }

  // Periodic restart, counted from boot.
  if (millis() > RESET_TIME) {
    ESP.restart();
  }

  delay(10);

  feedWatchdog();  // watchdog timer feed in main loop
}
