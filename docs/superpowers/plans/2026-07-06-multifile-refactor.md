# Multi-file Refactor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Split `WoL.ino` into 10 focused files with no behavior change, preparing a clean structure for Phase 3.

**Architecture:** Each `.h`/`.cpp` pair owns one responsibility (Telegram bot lifecycle, OTA, ping, external IP, uptime, Wake-on-LAN, watchdog, command dispatch). Shared objects (`WOL`) are declared `extern` in `globals.h`; `bot`/`secured_client` are owned and exposed by `telegram_bot.h`. All new files live directly in the sketch folder alongside `WoL.ino` (Arduino compiles/links every `.cpp`/`.ino` file in the sketch folder together — no subfolders, no separate build system).

**Tech Stack:** No new dependencies — same libraries as before (`AsyncTelegram2`, `WakeOnLan`, `ArduinoOTA`, `ESPping`, ESP-IDF `ping_sock`).

## Global Constraints

- **No behavior change.** Every command's text, timing, and logic must be identical after the split — this is pure reorganization. The one deliberate, called-out exception: `configTime()` and the TLS certificate setup now run a few hundred milliseconds later in the boot sequence (after Wi-Fi connects, bundled into `setupTelegramBot()`, instead of before `WiFi.begin()`). This is safe because neither call blocks on or depends on live connectivity at the moment it's made — TLS validation is only evaluated later, at the actual handshake inside `bot.begin()`.
- Every new `.cpp` file needs its **own complete set of includes** — Arduino `.cpp` files are separate translation units and do NOT get `WoL.ino`'s includes "for free" the way concatenated `.ino` files would.
- `#include <string>` (C++ stdlib, distinct from Arduino's `String`) is dropped — verified unused anywhere in the current file.
- Each new file must be placed directly in the sketch folder (same directory as `WoL.ino`, `config.h`, `secrets.h`) — not in a subfolder.
- No automated test harness exists; verification is manual, performed by the user on real hardware. **Do not attempt to compile this yourself** — no `arduino-cli` in this environment.
- Design reference: `docs/superpowers/specs/2026-07-06-multifile-refactor-design.md`.

---

### Task 1: Create `globals.h` and `watchdog.h`

**Files:**
- Create: `globals.h`
- Create: `watchdog.h`

**Interfaces:**
- Produces: `extern WakeOnLan WOL;` (`globals.h`) — consumed by Task 4 (`send_wol.cpp`) and Task 9 (`WoL.ino`, which defines it). `inline void initWatchdog();` and `inline void feedWatchdog();` (`watchdog.h`) — consumed by every later task that needs to feed or initialize the watchdog.

These two files have no dependencies on any other new file, so they go first.

- [ ] **Step 1: Create `globals.h`**

```cpp
#pragma once

#include <WakeOnLan.h>

extern WakeOnLan WOL;
```

- [ ] **Step 2: Create `watchdog.h`**

```cpp
#pragma once

#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <esp_task_wdt.h>
  #include <esp_arduino_version.h>
#endif

inline void initWatchdog() {
#if defined(ESP8266)
  ESP.wdtEnable(WDTO_8S);       // watchdog timer initialization- set to 8 sec
#elif defined(ARDUINO_ARCH_ESP32)
  #if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    esp_task_wdt_config_t wdt_config = {
      .timeout_ms = 8000,
      .idle_core_mask = 0,
      .trigger_panic = true
    };
    esp_task_wdt_reconfigure(&wdt_config);
  #else
    esp_task_wdt_init(8, true);
  #endif
  esp_task_wdt_add(NULL);
#endif
}

inline void feedWatchdog() {
#if defined(ESP8266)
  ESP.wdtFeed();
#elif defined(ARDUINO_ARCH_ESP32)
  esp_task_wdt_reset();
#endif
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "extern WakeOnLan WOL" globals.h`
Expected: one match.

Run: `grep -n "inline void initWatchdog\|inline void feedWatchdog" watchdog.h`
Expected: both present.

---

### Task 2: Create `telegram_bot.h` / `telegram_bot.cpp`

**Files:**
- Create: `telegram_bot.h`
- Create: `telegram_bot.cpp`

**Interfaces:**
- Consumes: `feedWatchdog()` (Task 1's `watchdog.h`), `BOT_TOKEN`/`MY_ID` (`secrets.h`), `BOT_MTBS` (`config.h`).
- Produces: `extern WiFiClientSecure secured_client;`, `extern AsyncTelegram2 bot;`, `void setupTelegramBot();` — `bot` is consumed by every later task that sends a Telegram message or reads an incoming one; `setupTelegramBot()` is called once from `WoL.ino`'s `setup()` (Task 9).

`setupTelegramBot()` bundles `configTime()`, the board-conditional TLS certificate setup, the bot token/formatting/update-time/`begin()` calls, the boot-backlog flush loop, and the final "Bot is alive!" send — everything the original `setup()` did for the bot, now in one place, called once Wi-Fi is confirmed connected.

- [ ] **Step 1: Create `telegram_bot.h`**

```cpp
#pragma once

#include <WiFiClientSecure.h>
#include <AsyncTelegram2.h>

extern WiFiClientSecure secured_client;
extern AsyncTelegram2 bot;

void setupTelegramBot();
```

- [ ] **Step 2: Create `telegram_bot.cpp`**

```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include "telegram_bot.h"
#include "watchdog.h"
#include "secrets.h"
#include "config.h"

#if defined(ESP8266)
X509List cert(telegram_cert);
#endif
WiFiClientSecure secured_client;
AsyncTelegram2 bot(secured_client);

void setupTelegramBot() {
  configTime(0, 0, "pool.ntp.org");      // get UTC time via NTP
#if defined(ESP8266)
  secured_client.setTrustAnchors(&cert); // Add root certificate for api.telegram.org
#elif defined(ARDUINO_ARCH_ESP32)
  secured_client.setCACert(telegram_cert); // Add root certificate for api.telegram.org
#endif

  bot.setTelegramToken(BOT_TOKEN);
  bot.setFormattingStyle(AsyncTelegram2::HTML);
  bot.setUpdateTime(BOT_MTBS);
  bot.begin();

  // Discard any messages sent while the bot was offline so they don't get
  // executed on startup - only messages sent after this point are handled.
  // AsyncTelegram2 polls asynchronously, so keep draining until 5 full
  // seconds pass with no message received (not just the first empty poll).
  bot.setUpdateTime(200);
  TBMessage flushMsg;
  unsigned long lastFlushMessageTime = millis();
  while (millis() - lastFlushMessageTime < 5000) {
    if (bot.getNewMessage(flushMsg)) {
      lastFlushMessageTime = millis();
    }
    feedWatchdog();
    delay(50);
  }
  bot.setUpdateTime(BOT_MTBS);

  bot.sendTo(MY_ID, "Bot is alive!");
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "extern WiFiClientSecure secured_client\|extern AsyncTelegram2 bot\|void setupTelegramBot" telegram_bot.h`
Expected: all three present.

Run: `grep -n "telegram_cert\|BOT_TOKEN\|MY_ID\|BOT_MTBS" telegram_bot.cpp`
Expected: all four identifiers appear, matching their original usage in the monolithic file's bot-setup code.

---

### Task 3: Create `ota.h` / `ota.cpp`

**Files:**
- Create: `ota.h`
- Create: `ota.cpp`

**Interfaces:**
- Consumes: `feedWatchdog()` (`watchdog.h`), `bot` (Task 2's `telegram_bot.h`), `MY_ID` (`secrets.h`), `OTA_WINDOW_MS` (`config.h`).
- Produces: `void setupOTA();`, `void handleOTA();`, `void triggerOTA();` — `setupOTA()`/`handleOTA()` are called from `WoL.ino`'s `setup()`/`loop()` (Task 9); `triggerOTA()` is called from the `/ota` command handler (Task 8's `commands.cpp`).

The OTA active-window state (`otaActive`/`otaWindowEnd`), global in the original file, becomes `static` — private to this file. No other code can read or set it directly anymore; it can only be triggered via `triggerOTA()` and serviced via `handleOTA()`.

- [ ] **Step 1: Create `ota.h`**

```cpp
#pragma once

void setupOTA();
void handleOTA();
void triggerOTA();
```

- [ ] **Step 2: Create `ota.cpp`**

```cpp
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
```

- [ ] **Step 3: Verify**

Run: `grep -n "otaActive\|otaWindowEnd" ota.cpp`
Expected: both are declared `static` and appear only in this file — confirm no other file in the sketch folder references them once Task 9 is done (re-check at the final Task 10 sweep).

Run: `grep -c "feedWatchdog()" ota.cpp`
Expected: `2` (inside `onStart` and `onProgress`).

Run: `grep -n "bot.sendTo(MY_ID" ota.cpp`
Expected: 3 matches (`onStart`, `onEnd`, `onError`) — none inside `onProgress`.

---

### Task 4: Create `send_wol.h` / `send_wol.cpp`

**Files:**
- Create: `send_wol.h`
- Create: `send_wol.cpp`

**Interfaces:**
- Consumes: `WOL` (Task 1's `globals.h`), `MAC_ADDR` (`secrets.h`), `ledPin` (`config.h`).
- Produces: `void sendWOL();` — consumed by the `/wol` command handler in Task 8's `commands.cpp`.

- [ ] **Step 1: Create `send_wol.h`**

```cpp
#pragma once

void sendWOL();
```

- [ ] **Step 2: Create `send_wol.cpp`**

```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <WakeOnLan.h>

#include "send_wol.h"
#include "globals.h"
#include "secrets.h"
#include "config.h"

void sendWOL() {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(MAC_ADDR); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "sendMagicPacket\|MAC_ADDR\|ledPin" send_wol.cpp`
Expected: all three present, matching the original `sendWOL()` body exactly.

---

### Task 5: Create `ping.h` / `ping.cpp`

**Files:**
- Create: `ping.h`
- Create: `ping.cpp`

**Interfaces:**
- Consumes: `feedWatchdog()` (`watchdog.h`), `PC_IP` (`secrets.h`).
- Produces: `const String pingPc();` — consumed by the `/ping` command handler in Task 8's `commands.cpp`.

- [ ] **Step 1: Create `ping.h`**

```cpp
#pragma once

#include <Arduino.h>

const String pingPc();
```

- [ ] **Step 2: Create `ping.cpp`**

```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESPping.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
  #include "ping/ping_sock.h"
  #include "lwip/ip_addr.h"
  #include "lwip/ip4_addr.h"
#endif

#include "ping.h"
#include "watchdog.h"
#include "secrets.h"

#if defined(ARDUINO_ARCH_ESP32)
static volatile bool pingSessionDone = false;
static volatile uint32_t pingReplyCount = 0;

static void onPingSuccess(esp_ping_handle_t hdl, void *args) {
  pingReplyCount = pingReplyCount + 1;
}

static void onPingEnd(esp_ping_handle_t hdl, void *args) {
  pingSessionDone = true;
}
#endif

const String pingPc() {
#if defined(ESP8266)
    bool ret = Ping.ping(PC_IP);
#elif defined(ARDUINO_ARCH_ESP32)
    pingReplyCount = 0;
    pingSessionDone = false;

    ip_addr_t target_addr;
    IP_ADDR4(&target_addr, PC_IP[0], PC_IP[1], PC_IP[2], PC_IP[3]);

    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    config.target_addr = target_addr;
    config.count = 5;

    esp_ping_callbacks_t cbs = {
      .cb_args = nullptr,
      .on_ping_success = onPingSuccess,
      .on_ping_timeout = nullptr,
      .on_ping_end = onPingEnd
    };

    esp_ping_handle_t ping;
    esp_ping_new_session(&config, &cbs, &ping);
    esp_ping_start(ping);

    unsigned long pingStart = millis();
    while (!pingSessionDone && millis() - pingStart < 10000) {
      feedWatchdog();
      delay(50);
    }

    esp_ping_stop(ping);
    esp_ping_delete_session(ping);

    bool ret = pingReplyCount > 0;
#endif
    String message = "PC is ";
    if (ret) {
      message += "connected";
    } else {
      message += "not connected";
    }
    return message;
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "Ping.ping\|esp_ping_new_session\|IP_ADDR4" ping.cpp`
Expected: `Ping.ping` inside the `#if defined(ESP8266)` branch, `esp_ping_new_session`/`IP_ADDR4` inside the `#elif defined(ARDUINO_ARCH_ESP32)` branch — matching the original board split exactly.

---

### Task 6: Create `external_ip.h` / `external_ip.cpp`

**Files:**
- Create: `external_ip.h`
- Create: `external_ip.cpp`

**Interfaces:**
- Consumes: `feedWatchdog()` (`watchdog.h`).
- Produces: `String getExternalIP();` — consumed by the `/extip` command handler in Task 8's `commands.cpp`.

- [ ] **Step 1: Create `external_ip.h`**

```cpp
#pragma once

#include <Arduino.h>

String getExternalIP();
```

- [ ] **Step 2: Create `external_ip.cpp`**

```cpp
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
```

- [ ] **Step 3: Verify**

Run: `grep -n "api.ipify.org\|WiFiClient client" external_ip.cpp`
Expected: `api.ipify.org` appears twice, `WiFiClient client;` once — matching the original `getExternalIP()` body exactly.

---

### Task 7: Create `uptime.h` / `uptime.cpp`

**Files:**
- Create: `uptime.h`
- Create: `uptime.cpp`

**Interfaces:**
- Consumes: nothing.
- Produces: `String formatUptime();` — consumed by the `/uptime` command handler in Task 8's `commands.cpp`.

This file needs no board-conditional includes at all — it only uses `millis()`/`String`, available from plain `<Arduino.h>` on every board.

- [ ] **Step 1: Create `uptime.h`**

```cpp
#pragma once

#include <Arduino.h>

String formatUptime();
```

- [ ] **Step 2: Create `uptime.cpp`**

```cpp
#include <Arduino.h>

#include "uptime.h"

String formatUptime() {
  unsigned long totalSeconds = millis() / 1000;
  unsigned long days = totalSeconds / 86400;
  unsigned long hours = (totalSeconds % 86400) / 3600;
  unsigned long minutes = (totalSeconds % 3600) / 60;
  unsigned long seconds = totalSeconds % 60;

  String result = "Uptime: ";
  result += String(days) + "d ";
  result += String(hours) + "h ";
  result += String(minutes) + "m ";
  result += String(seconds) + "s";
  return result;
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "formatUptime" uptime.h uptime.cpp`
Expected: appears once in each file.

---

### Task 8: Create `commands.h` / `commands.cpp`

**Files:**
- Create: `commands.h`
- Create: `commands.cpp`

**Interfaces:**
- Consumes: `bot` (Task 2's `telegram_bot.h`), `sendWOL()` (Task 4), `pingPc()` (Task 5), `getExternalIP()` (Task 6), `formatUptime()` (Task 7), `triggerOTA()` (Task 3), `MY_ID` (`secrets.h`), `ledPin`/`HWpin`/`PWpin` (`config.h`).
- Produces: `void handleNewMessage(TBMessage &msg);` — consumed by `WoL.ino`'s `loop()` (Task 9).

This is the full command dispatch chain, unchanged from the current `handleNewMessage`, except the `/ota` branch now calls `triggerOTA()` instead of touching `otaActive`/`otaWindowEnd` directly (that state is now private to `ota.cpp`, per Task 3).

- [ ] **Step 1: Create `commands.h`**

```cpp
#pragma once

#include <AsyncTelegram2.h>

void handleNewMessage(TBMessage &msg);
```

- [ ] **Step 2: Create `commands.cpp`**

```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include "commands.h"
#include "telegram_bot.h"
#include "send_wol.h"
#include "ping.h"
#include "external_ip.h"
#include "uptime.h"
#include "ota.h"
#include "secrets.h"
#include "config.h"

void handleNewMessage(TBMessage &msg) {

  Serial.print("handleNewMessage from ");
  Serial.println((long)msg.sender.id);

  if (msg.sender.id != MY_ID) return;

  String text = msg.text;

  String from_name = msg.sender.firstName;
  if (from_name == "") from_name = "Guest";

  if (text == "/wol") {
    sendWOL();
    bot.sendMessage(msg, "WoL Packet sent!");
  }
  else if (text == "/alive") {
    bot.sendMessage(msg, "yuuup!");
  }
  else if (text == "/ping") {
    bot.sendMessage(msg, "Pinging PC....");
    bot.sendMessage(msg, pingPc());
  }
  else if (text == "/extip") {
    bot.sendMessage(msg, "Checking external IP....");
    bot.sendMessage(msg, getExternalIP());
  }
  else if (text == "/uptime") {
    bot.sendMessage(msg, formatUptime());
  }
  else if (text == "/ledon") {
    digitalWrite(ledPin, LOW); // turn the LED on
    bot.sendMessage(msg, "Led is ON");
  }
  else if (text == "/ledoff") {
    digitalWrite(ledPin, HIGH); // turn the LED off
    bot.sendMessage(msg, "Led is OFF");
  }
  else if (text == "/ota") {
    triggerOTA();
    bot.sendMessage(msg, "OTA update mode enabled for 5 minutes. Device IP: " + WiFi.localIP().toString());
  }
  else if (text == "/hwtog") {

    if (digitalRead(PWpin)) {
      bot.sendMessage(msg, "Powering On the PC thrugh HW...");
    } else {
      bot.sendMessage(msg, "Powering Off the PC thrugh HW...");
    }

    delay(500);
    digitalWrite(HWpin, LOW);
    delay(500);
    digitalWrite(HWpin, HIGH);

    delay(3000);

    if (!digitalRead(PWpin)) {
      bot.sendMessage(msg, "PC is now Powerd on");
    } else {
      bot.sendMessage(msg, "PC is now Powerd off");
    }
  }
  else if (text == "/pwstat") {
    if (!digitalRead(PWpin)) {
      bot.sendMessage(msg, "The PC is Powerd on");
    } else {
      bot.sendMessage(msg, "The PC is Powerd off");
    }
  }
  else if (text == "/start") {
    String welcome = "Welcome to <b>PCman Bot</b>, " + from_name + ".\n";
    welcome += "This bot lets you remotely control your computer through an ESP.\n\n";
    welcome += "<b>Power control</b>\n";
    welcome += "/wol - Send a Wake-on-LAN packet\n";
    welcome += "/hwtog - Toggle the PC's physical power switch\n";
    welcome += "/pwstat - Check the PC's power status\n\n";
    welcome += "<b>Diagnostics</b>\n";
    welcome += "/ping - Check the PC's network status\n";
    welcome += "/extip - Check the ESP's external IP\n";
    welcome += "/uptime - Check how long the bot has been running\n";
    welcome += "/alive - Check the bot status\n\n";
    welcome += "<b>ESP controls</b>\n";
    welcome += "/ledon / /ledoff - Toggle the onboard LED\n";
    welcome += "/ota - Enable OTA firmware update mode for 5 minutes\n";

    bot.sendMessage(msg, welcome);
  }
}
```

- [ ] **Step 3: Verify**

Run: `grep -c "else if (text ==" commands.cpp`
Expected: `10` (the initial `/wol` `if`, plus 10 `else if` branches: `/alive`, `/ping`, `/extip`, `/uptime`, `/ledon`, `/ledoff`, `/ota`, `/hwtog`, `/pwstat`, `/start` — 11 commands total).

Run: `grep -n "triggerOTA()\|otaActive\|otaWindowEnd" commands.cpp`
Expected: only `triggerOTA()` appears — no direct references to `otaActive`/`otaWindowEnd` (those are private to `ota.cpp` now).

---

### Task 9: Rewrite `WoL.ino` to be minimal

**Files:**
- Modify: `WoL.ino` (replace the entire file)

**Interfaces:**
- Consumes: everything produced by Tasks 1-8 (`globals.h`, `watchdog.h`, `telegram_bot.h`, `ota.h`, `commands.h`), plus `secrets.h`/`config.h` directly.
- Produces: nothing new — this is the final integration point.

**Files this task DELETES logic from:** all of the command-handling, `sendWOL()`, `formatUptime()`, the ping callbacks/`pingPc()`, and `getExternalIP()` that used to live in `WoL.ino` are now gone from this file entirely — they live in the files Tasks 1-8 created. `WoL.ino` keeps only: the board/platform include block, `secrets.h`/`config.h` includes, the `WOL`/`UDP`/`previousReset` global definitions, and `setup()`/`loop()`.

**A deliberate ordering note (see Global Constraints):** `configTime()` and the TLS cert setup now run inside `setupTelegramBot()`, called after Wi-Fi connects — a few hundred milliseconds later than their original position (which was before `WiFi.begin()`). This is safe per the reasoning in Global Constraints.

- [ ] **Step 1: Replace the entire contents of `WoL.ino`**

```cpp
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

unsigned long previousReset;

WiFiUDP UDP;
WakeOnLan WOL(UDP);

void setup() {
  pinMode(ledPin, OUTPUT); // initialize digital ledPin as an output.
  pinMode(HWpin, OUTPUT);
  pinMode(PWpin, INPUT);
  delay(10);
  digitalWrite(ledPin, LOW); // initialize pin as off (active LOW)
  digitalWrite(HWpin, HIGH);

  initWatchdog();

  Serial.begin(115200);         // Start the Serial communication to send messages to the computer

  const char* ssid = SECRET_SSID;
  const char* password = SECRET_PASS;
  WiFi.begin(ssid, password);             // Connect to the network

  delay(1200);

  Serial.println();
  Serial.print("Connecting to ");
  Serial.print(ssid);

  while (WiFi.status() != WL_CONNECTED) { // Wait for the Wi-Fi to connect
    delay(500);
    Serial.print('.');
  }
  Serial.println(" OK");
  Serial.print("\nWiFi connected. IP address:\t");
  Serial.println(WiFi.localIP());

  WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());

  setupOTA();
  setupTelegramBot();

  digitalWrite(ledPin, HIGH); // turn the LED on
  feedWatchdog();  //  watchdog timer feed
}

void loop() {
  handleOTA();

  TBMessage msg;
  if (bot.getNewMessage(msg)) {
    handleNewMessage(msg);
  }

  if (millis() - previousReset > RESET_TIME) {
    ESP.restart();
  }

  delay(10);

  feedWatchdog();  // watchdog timer feed in main loop
}
```

- [ ] **Step 2: Verify**

Run: `wc -l WoL.ino`
Expected: roughly 70-80 lines (down from ~390 before the refactor).

Run: `grep -n "handleNewMessage\|sendWOL\|formatUptime\|pingPc\|getExternalIP" WoL.ino`
Expected: only `handleNewMessage(msg)` (the call site in `loop()`) — no function *definitions* for any of these remain in `WoL.ino`.

Run: `grep -n "#include" WoL.ino`
Expected: exactly the include list from Step 1 above — `ESP8266WiFi.h`/`WiFi.h` (board-conditional), `WiFiUdp.h`, `WakeOnLan.h`, `secrets.h`, `config.h`, `globals.h`, `watchdog.h`, `telegram_bot.h`, `ota.h`, `commands.h`.

---

### Task 10: Full read-through and handoff for manual multi-board testing

**Files:**
- Read only: `WoL.ino`, `globals.h`, `watchdog.h`, `telegram_bot.h`, `telegram_bot.cpp`, `ota.h`, `ota.cpp`, `send_wol.h`, `send_wol.cpp`, `ping.h`, `ping.cpp`, `external_ip.h`, `external_ip.cpp`, `uptime.h`, `uptime.cpp`, `commands.h`, `commands.cpp`

No code changes in this task — a consolidated cross-file check before handing the sketch to the user for real hardware testing, since there is no compiler available in this environment and a missing include or a typo'd `extern` would only surface at compile time.

- [ ] **Step 1: Confirm every symbol used across file boundaries has a matching `extern`/prototype**

For each of these, confirm the symbol is declared in a header (via `extern` or a function prototype) and defined in exactly one `.cpp`/`.ino` file:
- `WOL` — declared `extern` in `globals.h`; defined in `WoL.ino`.
- `bot`, `secured_client` — declared `extern` in `telegram_bot.h`; defined in `telegram_bot.cpp`.
- `sendWOL()`, `pingPc()`, `getExternalIP()`, `formatUptime()`, `setupTelegramBot()`, `setupOTA()`, `handleOTA()`, `triggerOTA()`, `handleNewMessage()` — each declared in its own header, defined in exactly its own `.cpp`.

- [ ] **Step 2: Confirm every `.cpp` file includes what it uses**

Read each `.cpp` file and confirm: any file using `digitalWrite`/`digitalRead`/`delay`/`millis`/`Serial`/`String` has either the board-conditional WiFi include or plain `<Arduino.h>` at its top; any file using `WiFi.*` has the board-conditional WiFi include (not just `<Arduino.h>`); any file referencing a macro/constant from `secrets.h` or `config.h` includes that header directly (not relying on transitive inclusion via another header).

- [ ] **Step 3: Grep sweep for leftover monolithic-file remnants**

```
grep -rn "otaActive\|otaWindowEnd" *.ino *.cpp
```
Expected: matches only in `ota.cpp` (where they're `static`) — no other file references them.

```
grep -c "void handleNewMessage" commands.h commands.cpp
```
Expected: `1` in each (the prototype and the definition).

```
grep -rn "std::string\|#include <string>" *.ino *.cpp *.h
```
Expected: no matches — confirms the unused stdlib include was dropped everywhere, not just from `WoL.ino`.

- [ ] **Step 4: Hand off for manual hardware verification — do not attempt this yourself**

Report to the user that the refactor is complete, and ask them to:

1. Compile and flash ESP8266 and the ESP32-C3 Super Mini (plain ESP32 remains optional per existing project status). This is the most important test for this task: **a compile failure here would mean a missing include or extern was missed** — report the exact compiler error back if this happens, since these are usually pinpoint-fixable (undefined reference, or a type not declared).
2. Exercise every command (`/wol`, `/alive`, `/ping`, `/extip`, `/uptime`, `/ledon`, `/ledoff`, `/ota`, `/hwtog`, `/pwstat`, `/start`) and confirm identical behavior to before the refactor.
3. Confirm the boot sequence (Wi-Fi connect, backlog flush, "Bot is alive!") and the periodic safety restart are unaffected.
4. Confirm `/ota` still opens a working 5-minute OTA window with the same notification behavior as before.

Do not mark this task done until the user confirms testing results.

---

## Self-Review Notes

- **Spec coverage:** every file in the spec's module table has a task creating it (Tasks 1-8), `WoL.ino`'s reduction to orchestration-only is Task 9, the "no behavior change" constraint (including the one deliberate `configTime()`/TLS-setup reordering) is called out in Global Constraints and Task 9, and the manual multi-board test handoff is Task 10.
- **Placeholder scan:** no TBD/TODO; every file's complete content is shown in full in its creating task.
- **Type/identifier consistency:** `pingPc()`, `getExternalIP()`, `formatUptime()`, `sendWOL()` keep their exact original signatures (including `pingPc()`'s `const String` return type, preserved verbatim rather than "cleaned up," since this refactor is reorganization only). `triggerOTA()` (Task 3) is called exactly as declared from `commands.cpp` (Task 8) with no parameters, matching. `bot`/`secured_client`/`WOL` externs match their defining declarations' types exactly (`AsyncTelegram2`, `WiFiClientSecure`, `WakeOnLan`) across every task that touches them.
