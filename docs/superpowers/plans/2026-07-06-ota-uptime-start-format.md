# OTA Command, /uptime, and /start Reformat Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a command-gated OTA firmware update capability (`/ota`), a `/uptime` command, and a better-organized `/start` help message.

**Architecture:** `ArduinoOTA` (bundled with both ESP8266 and ESP32 Arduino cores, same API, no per-board branching) is initialized once in `setup()`; a global `otaActive`/`otaWindowEnd` pair gates whether `loop()` actually services it (`ArduinoOTA.handle()`) for 5 minutes after `/ota` is sent — there's no reliable way to fully deregister the service across both cores, so gating the service call is the standard safe pattern. `/uptime` and the `/start` reformat are independent, simpler additions to `handleNewMessage`.

**Tech Stack:** `ArduinoOTA` (built into both Arduino cores, no install needed).

## Global Constraints

- No OTA password (per spec, user's explicit choice).
- The OTA window is exactly 5 minutes from when `/ota` is sent; outside that window `loop()` must not call `ArduinoOTA.handle()` at all.
- `feedWatchdog()` (existing helper) must be called in both `ArduinoOTA.onStart()` and `.onProgress()` — flash erase/write during OTA can exceed the watchdog timeout otherwise (per spec).
- Telegram notifications happen in `onStart()` and `onEnd()`/`onError()` only — **never** in `onProgress()` (per spec, to avoid contending with the OTA data transfer for radio/TCP time, especially on ESP8266).
- No functional change to any existing command (`/wol`, `/alive`, `/ping`, `/extip`, `/ledon`, `/ledoff`, `/hwtog`, `/pwstat`) beyond the `/start` text reorganization.
- No automated test harness exists; verification is manual, performed by the user on real hardware. **Do not attempt to compile this yourself** — no `arduino-cli` in this environment.
- Design reference: `docs/superpowers/specs/2026-07-06-ota-uptime-start-format-design.md`.

---

### Task 1: OTA update command

**Files:**
- Modify: `config.h` (add the OTA window duration constant)
- Modify: `WoL.ino` (include, global state, `setup()` wiring, `/ota` command handler, `loop()` gating)

**Interfaces:**
- Consumes: `feedWatchdog()`, `bot` (global `AsyncTelegram2`), `MY_ID`, `WiFi.localIP()` (all existing).
- Produces: `OTA_WINDOW_MS` (constant, `config.h`), `bool otaActive`, `unsigned long otaWindowEnd` (globals in `WoL.ino`) — not consumed by later tasks in this plan, but part of this feature's own state.

- [ ] **Step 1: Add the OTA window constant to `config.h`**

Find (the last two lines of `config.h`):
```cpp
const unsigned long BOT_MTBS = 3000;        // mean time between scan messages
const unsigned long RESET_TIME = 36000000;  // periodic self-restart interval
```

Replace with:
```cpp
const unsigned long BOT_MTBS = 3000;        // mean time between scan messages
const unsigned long RESET_TIME = 36000000;  // periodic self-restart interval
const unsigned long OTA_WINDOW_MS = 5UL * 60UL * 1000UL;  // how long /ota keeps the OTA listener active
```

- [ ] **Step 2: Add the `ArduinoOTA` include**

Find:
```cpp
#include <WiFiClientSecure.h>
#include <AsyncTelegram2.h>
#include <WiFiUdp.h>
#include <WakeOnLan.h>
#include <string>
```

Replace with:
```cpp
#include <WiFiClientSecure.h>
#include <AsyncTelegram2.h>
#include <WiFiUdp.h>
#include <WakeOnLan.h>
#include <ArduinoOTA.h>
#include <string>
```

- [ ] **Step 3: Add the OTA state globals**

Find:
```cpp
const char* ssid = SECRET_SSID;
const char* password = SECRET_PASS;
unsigned long previousReset;
```

Replace with:
```cpp
const char* ssid = SECRET_SSID;
const char* password = SECRET_PASS;
unsigned long previousReset;
bool otaActive = false;
unsigned long otaWindowEnd = 0;
```

- [ ] **Step 4: Wire up `ArduinoOTA` in `setup()`, right after `WOL.calculateBroadcastAddress(...)`**

Find:
```cpp
  WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());

  bot.setTelegramToken(BOT_TOKEN);
```

Replace with:
```cpp
  WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());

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

  bot.setTelegramToken(BOT_TOKEN);
```

- [ ] **Step 5: Add the `/ota` command branch, right after `/ledoff`**

Find:
```cpp
  else if (text == "/ledoff") {
    digitalWrite(ledPin, HIGH); // turn the LED off
    bot.sendMessage(msg, "Led is OFF");
  }
  else if (text == "/hwtog") {
```

Replace with:
```cpp
  else if (text == "/ledoff") {
    digitalWrite(ledPin, HIGH); // turn the LED off
    bot.sendMessage(msg, "Led is OFF");
  }
  else if (text == "/ota") {
    otaActive = true;
    otaWindowEnd = millis() + OTA_WINDOW_MS;
    bot.sendMessage(msg, "OTA update mode enabled for 5 minutes. Device IP: " + WiFi.localIP().toString());
  }
  else if (text == "/hwtog") {
```

- [ ] **Step 6: Gate `ArduinoOTA.handle()` in `loop()`, as the first thing in the function**

Find:
```cpp
void loop() {
  TBMessage msg;
  if (bot.getNewMessage(msg)) {
    handleNewMessage(msg);
  }
```

Replace with:
```cpp
void loop() {
  if (otaActive) {
    ArduinoOTA.handle();
    if (millis() > otaWindowEnd) {
      otaActive = false;
    }
  }

  TBMessage msg;
  if (bot.getNewMessage(msg)) {
    handleNewMessage(msg);
  }
```

- [ ] **Step 7: Verify**

Run: `grep -n "ArduinoOTA\|otaActive\|otaWindowEnd\|OTA_WINDOW_MS" WoL.ino config.h`
Expected: `OTA_WINDOW_MS` appears in `config.h` (definition) and once in `WoL.ino` (used in the `/ota` handler). `ArduinoOTA` appears 8 times total in `WoL.ino`: the include line, plus 7 call sites in `setup()`/`loop()` (`setHostname`, `onStart`, `onProgress`, `onEnd`, `onError`, `begin`, `handle`). `otaActive` appears 4 times (global declaration, `/ota` handler, and twice in `loop()`'s gating). `otaWindowEnd` appears 3 times (global declaration, `/ota` handler, `loop()`'s comparison).

Run: `grep -n "feedWatchdog()" WoL.ino`
Expected: two new matches inside the `onStart`/`onProgress` lambdas, in addition to all the pre-existing call sites from earlier phases.

---

### Task 2: `/uptime` command

**Files:**
- Modify: `WoL.ino` (new `formatUptime()` helper, and a command branch in `handleNewMessage`)

**Interfaces:**
- Consumes: nothing new.
- Produces: `String formatUptime()` — called once, from this task's own command branch.

- [ ] **Step 1: Add the `formatUptime()` helper, right after `sendWOL()`**

Find:
```cpp
void sendWOL() {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(MAC_ADDR); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}
```

Replace with:
```cpp
void sendWOL() {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(MAC_ADDR); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}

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

- [ ] **Step 2: Add the `/uptime` command branch, right after `/extip`**

Find:
```cpp
  else if (text == "/extip") {
    bot.sendMessage(msg, "Checking external IP....");
    bot.sendMessage(msg, getExternalIP());
  }
  else if (text == "/ledon") {
```

Replace with:
```cpp
  else if (text == "/extip") {
    bot.sendMessage(msg, "Checking external IP....");
    bot.sendMessage(msg, getExternalIP());
  }
  else if (text == "/uptime") {
    bot.sendMessage(msg, formatUptime());
  }
  else if (text == "/ledon") {
```

- [ ] **Step 3: Verify**

Run: `grep -n "formatUptime\|\"/uptime\"" WoL.ino`
Expected: `formatUptime` appears twice (function definition, call site); `"/uptime"` appears once (the command condition).

---

### Task 3: Reformat `/start`

**Files:**
- Modify: `WoL.ino` (the `/start` branch inside `handleNewMessage`)

**Interfaces:** none — this only changes the text `/start` sends.

- [ ] **Step 1: Replace the `/start` branch's message construction**

Find:
```cpp
  else if (text == "/start") {
    String welcome = "Welcome to <b>PCman Bot</b>, " + from_name + ".\n";
    welcome += "This bot allows you to remotely control your computer using an ESP.\n\n";
    welcome += "Here are the available commands:\n";
    welcome += "/wol : Send a WOL Packet\n";
    welcome += "/alive : Check the bot status\n";
    welcome += "/ledon : Switch the Led ON\n";
    welcome += "/ledoff : Switch the Led OFF\n";
    welcome += "/pwstat : Check the PC's Power status\n";
    welcome += "/ping : Check the PC's network status\n";
    welcome += "/extip : Check the ESP's external IP\n";
    welcome += "/hwtog : Toggle the PC's HW power switch\n";

    bot.sendMessage(msg, welcome);
  }
```

Replace with:
```cpp
  else if (text == "/start") {
    String welcome = "Welcome to <b>PCman Bot</b>, " + from_name + ".\n";
    welcome += "This bot lets you remotely control your computer through an ESP.\n\n";
    welcome += "<b>Power control</b>\n";
    welcome += "<code>/wol</code> - Send a Wake-on-LAN packet\n";
    welcome += "<code>/hwtog</code> - Toggle the PC's physical power switch\n";
    welcome += "<code>/pwstat</code> - Check the PC's power status\n\n";
    welcome += "<b>Diagnostics</b>\n";
    welcome += "<code>/ping</code> - Check the PC's network status\n";
    welcome += "<code>/extip</code> - Check the ESP's external IP\n";
    welcome += "<code>/uptime</code> - Check how long the bot has been running\n";
    welcome += "<code>/alive</code> - Check the bot status\n\n";
    welcome += "<b>ESP controls</b>\n";
    welcome += "<code>/ledon</code> / <code>/ledoff</code> - Toggle the onboard LED\n";
    welcome += "<code>/ota</code> - Enable OTA firmware update mode for 5 minutes\n";

    bot.sendMessage(msg, welcome);
  }
```

- [ ] **Step 2: Verify**

Run: `grep -n "Power control\|Diagnostics\|ESP controls" WoL.ino`
Expected: all three section headers present, each once.

Run: `grep -n "Here are the available commands" WoL.ino`
Expected: no matches — the old flat-list intro line is gone.

---

### Task 4: Full read-through and handoff for manual multi-board testing

**Files:**
- Read only: `WoL.ino`, `config.h`

No code changes in this task — a consolidated self-check before handing the sketch to the user for real hardware testing, since there is no compiler available in this environment.

- [ ] **Step 1: Read the full `WoL.ino` top-to-bottom**

Confirm:
- `#include <ArduinoOTA.h>` is present alongside the other unconditional includes (not inside the `#if defined(ESP8266)`/`#elif defined(ARDUINO_ARCH_ESP32)` block — `ArduinoOTA` needs no per-board branching).
- `otaActive`/`otaWindowEnd` globals exist; `OTA_WINDOW_MS` is defined in `config.h`.
- `setup()` calls `ArduinoOTA.setHostname(...)`, registers all four callbacks (`onStart`, `onProgress`, `onEnd`, `onError`), then `ArduinoOTA.begin()` — all unconditionally, once.
- `onStart`/`onProgress` call `feedWatchdog()`; only `onStart`/`onEnd`/`onError` call `bot.sendTo(...)` — `onProgress` does not send any Telegram message.
- `loop()`'s first lines gate `ArduinoOTA.handle()` behind `otaActive`, with the window auto-expiring via `otaWindowEnd`.
- `handleNewMessage` has both a `/ota` branch (setting `otaActive`/`otaWindowEnd` and replying with the device's IP) and a `/uptime` branch (replying with `formatUptime()`'s result).
- The `/start` branch's text is fully reorganized into the three sections (Power control, Diagnostics, ESP controls) with no leftover reference to the old flat-list intro line.
- Nothing else in the file changed — `/ping`, `/extip`'s `getExternalIP()`, Wake-on-LAN, GPIO/relay logic, the Telegram bot's TLS setup, and the boot-backlog flush are untouched.

- [ ] **Step 2: Grep sweep for correctness**

```
grep -c "ArduinoOTA" WoL.ino
```
Expected: `8` (1 include + `setHostname`, `onStart`, `onProgress`, `onEnd`, `onError`, `begin`, `handle`).

```
grep -n "bot.sendTo(MY_ID" WoL.ino
```
Expected: 4 matches total — the pre-existing "Bot is alive!" call from Phase 1's `setup()`, plus this feature's `onStart`, `onEnd`, and `onError` calls. No match inside `onProgress`.

```
grep -n "Here are the available commands" WoL.ino
```
Expected: no matches (Task 3 already confirmed this, re-checked here as part of the full sweep).

- [ ] **Step 3: Hand off for manual hardware verification — do not attempt this yourself**

Report to the user that the code changes are complete, and ask them to:

1. Compile and flash ESP8266 and the ESP32-C3 Super Mini (plain ESP32 remains optional per existing project status). No new library install is required — `ArduinoOTA` is bundled with both cores.
2. Send `/start` and confirm the reformatted, grouped help text renders correctly (bold section headers, monospace command names, no leftover flat-list text).
3. Send `/uptime` shortly after boot and confirm it reports a small, correct duration (e.g. "Uptime: 0d 0h 2m 15s").
4. Send `/ota`, confirm the reply includes the device's IP, then attempt an actual OTA upload from the Arduino IDE (Tools > Port > network port, or by IP if mDNS discovery doesn't show it) within the 5-minute window, and confirm it succeeds and the device reboots into the new firmware.
5. Confirm the "OTA update starting..." message arrives right when the upload begins, and a completion message arrives right after (or an error message, if the upload fails partway).
6. If practical, confirm an OTA attempt made *after* the 5-minute window has elapsed is not serviced (the upload should fail/time out rather than succeed) — this is best-effort since it requires timing the attempt precisely.
7. Report back compiler errors verbatim if any board fails to build, and Serial/Telegram output verbatim if boot or any command misbehaves.

Do not mark this task done until the user confirms testing results.

---

## Self-Review Notes

- **Spec coverage:** OTA trigger model, no-password decision, watchdog feeding in `onStart`/`onProgress`, notification timing (Task 1); `/uptime` (Task 2); `/start` reformat with the exact three sections from the spec (Task 3); manual multi-board test handoff including the OTA-specific test steps (Task 4) — every spec section has a task.
- **Placeholder scan:** no TBD/TODO; every code block is complete and copy-pasteable, including the full lambda bodies for all four OTA callbacks.
- **Type/identifier consistency:** `formatUptime()` (Task 2) returns `String` and is called as `bot.sendMessage(msg, formatUptime())`, matching `bot.sendMessage`'s existing `(const TBMessage&, const String&)` overload already used identically for `pingPc()` and `getExternalIP()`. `otaActive`/`otaWindowEnd`/`OTA_WINDOW_MS` are used with matching names and types everywhere they appear across Task 1's steps and Task 4's verification.
