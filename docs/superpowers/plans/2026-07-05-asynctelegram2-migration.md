# AsyncTelegram2 Migration (Phase 1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace `UniversalTelegramBot` with `AsyncTelegram2` across all three boards (ESP8266/ESP32/ESP32-C3), preserving every existing command's behavior, with no ESP32/C3 bootloops.

**Architecture:** `AsyncTelegram2` takes our existing, already-board-conditional `WiFiClientSecure secured_client` object directly — no per-board branching is needed for the bot library itself, only the TLS certificate source symbol changes (from `TELEGRAM_CERTIFICATE_ROOT`, provided by the old library, to `telegram_cert`, provided by the new one). The polling loop is rewritten around the library's single-message-per-call `getNewMessage()` API instead of the old batch `getUpdates()`/array pattern, and the boot-time backlog-flush fix (Phase 0) is re-implemented against the new API using a "silence window" strategy, since `AsyncTelegram2` polls asynchronously and a naive one-shot drain could stop prematurely before a real backlog is empty.

**Tech Stack:** `AsyncTelegram2` (cotestatnt) instead of `UniversalTelegramBot`; everything else (WakeOnLan, ESPping/ping_sock, ESP8266WiFi/WiFi, esp_task_wdt) unchanged.

## Global Constraints

- No behavioral change to any of the 8 existing commands (`/start`, `/alive`, `/wol`, `/ping`, `/ledon`, `/ledoff`, `/hwtog`, `/pwstat`) beyond the `/start` welcome text switching from legacy Markdown to HTML bold tags (per spec).
- Strict TLS certificate validation stays on for all boards — do **not** call `enableInsecureFallback()` (per spec).
- The boot-time backlog flush (messages sent while the bot was offline must be discarded, not executed) must be preserved (per spec and Phase 0 history).
- `/ping`, Wake-on-LAN, GPIO/relay logic, watchdog handling, and the `config.h`/`secrets.h` split are out of scope — untouched by this migration (per spec).
- No automated test harness exists; verification is manual, performed by the user on real hardware. **Do not attempt to compile this yourself** — no `arduino-cli` in this environment.
- The user needs to install the `AsyncTelegram2` library (by cotestatnt) in their Arduino environment before compiling — call this out explicitly since they're unfamiliar with the library.
- Design reference: `docs/superpowers/specs/2026-07-05-asynctelegram2-migration-design.md`.

---

### Task 1: Change `MY_ID` from a string to a numeric literal

**Files:**
- Modify: `secrets.h`
- Modify: `secrets.h.example`

**Interfaces:**
- Produces: `MY_ID` as an unquoted integer literal (was a quoted string), consumed by Task 4's `msg.sender.id != MY_ID` integer comparison.

`AsyncTelegram2`'s `TBMessage.sender.id` field is `int64_t`, not a `String` — the old string-based `MY_ID` macro must become numeric so the later integer comparison compiles and works correctly.

- [ ] **Step 1: Edit `secrets.h`**

Replace:
```cpp
#define MY_ID       "<your-telegram-user-id>"
```
With:
```cpp
#define MY_ID       <your-telegram-user-id>
```

- [ ] **Step 2: Edit `secrets.h.example`**

Replace:
```cpp
#define MY_ID       "your-telegram-user-id"
```
With:
```cpp
#define MY_ID       123456789
```

- [ ] **Step 3: Verify**

Run: `grep -n "MY_ID" secrets.h secrets.h.example`
Expected: both lines show an unquoted numeric literal, no quotation marks around the value.

---

### Task 2: Swap the library include, bot object, and TLS certificate symbol

**Files:**
- Modify: `WoL.ino` (top-of-file includes and global object declarations, roughly lines 1-40 as of the current file)

**Interfaces:**
- Consumes: `secured_client` (existing `WiFiClientSecure` global), `BOT_TOKEN` (from `secrets.h`).
- Produces: `AsyncTelegram2 bot(secured_client);` global object, consumed by every later task that calls `bot.*`. `telegram_cert` (a `const char[]` PROGMEM string provided by `AsyncTelegram2.h`'s bundled `tg_certificate.h`) replaces `TELEGRAM_CERTIFICATE_ROOT` as the TLS root certificate source.

**Why the certificate symbol changes:** the current code's `TELEGRAM_CERTIFICATE_ROOT` macro is provided transitively by `UniversalTelegramBot.h`. Once that include is removed, that macro no longer exists. `AsyncTelegram2.h` bundles its own root certificate for `api.telegram.org` under the name `telegram_cert` instead — this was confirmed by reading `AsyncTelegram2`'s source (`src/tg_certificate.h`) directly, not assumed.

- [ ] **Step 1: Replace the `#include <UniversalTelegramBot.h>` line**

Find:
```cpp
#include <UniversalTelegramBot.h>
```
Replace with:
```cpp
#include <AsyncTelegram2.h>
```

- [ ] **Step 2: Replace the `X509List cert(...)` line (ESP8266-only global)**

Find:
```cpp
#if defined(ESP8266)
X509List cert(TELEGRAM_CERTIFICATE_ROOT);
#endif
```
Replace with:
```cpp
#if defined(ESP8266)
X509List cert(telegram_cert);
#endif
```

- [ ] **Step 3: Replace the bot object declaration**

Find:
```cpp
WiFiClientSecure secured_client;
UniversalTelegramBot bot(BOT_TOKEN, secured_client);
```
Replace with:
```cpp
WiFiClientSecure secured_client;
AsyncTelegram2 bot(secured_client);
```

- [ ] **Step 4: Verify**

Run: `grep -n "UniversalTelegramBot\|AsyncTelegram2\|TELEGRAM_CERTIFICATE_ROOT\|telegram_cert" WoL.ino`
Expected: no `UniversalTelegramBot` or `TELEGRAM_CERTIFICATE_ROOT` matches remain; `AsyncTelegram2` appears in the include and the object declaration; `telegram_cert` appears once (the `X509List` line).

---

### Task 3: Update `setup()` — token/formatting/begin, and the boot backlog flush

**Files:**
- Modify: `WoL.ino` (the `setup()` function's TLS cert branch, and the code from `WiFi.begin(...)` through the end of `setup()`)

**Interfaces:**
- Consumes: `bot` (from Task 2), `BOT_TOKEN`, `BOT_MTBS`, `MY_ID` (numeric, from Task 1), `feedWatchdog()` (existing helper, unchanged).
- Produces: a running, authenticated `bot` connection by the end of `setup()`, with any pre-boot Telegram backlog already drained.

**Why the flush needs a "silence window" instead of a simple while-loop:** `AsyncTelegram2` polls Telegram asynchronously — a single `getNewMessage()` call can return `false` simply because the network response for an in-flight request hasn't arrived yet, not because the backlog is actually empty. A naive `while (bot.getNewMessage(msg))` could stop after the very first false result even though more backlogged messages are still queued server-side. Instead, this flush keeps polling until **5 continuous seconds pass with no message received**, resetting that timer every time a message *is* found — this reliably drains a backlog of any size while still terminating once it's actually empty. During the flush, polling is temporarily sped up (`setUpdateTime(200)`) so this doesn't take unnecessarily long, then restored to the normal `BOT_MTBS` cadence afterward.

- [ ] **Step 1: Update the TLS cert setup branch**

Find:
```cpp
#if defined(ESP8266)
  secured_client.setTrustAnchors(&cert); // Add root certificate for api.telegram.org
#elif defined(ARDUINO_ARCH_ESP32)
  secured_client.setCACert(TELEGRAM_CERTIFICATE_ROOT); // Add root certificate for api.telegram.org
#endif
```
Replace with:
```cpp
#if defined(ESP8266)
  secured_client.setTrustAnchors(&cert); // Add root certificate for api.telegram.org
#elif defined(ARDUINO_ARCH_ESP32)
  secured_client.setCACert(telegram_cert); // Add root certificate for api.telegram.org
#endif
```

- [ ] **Step 2: Replace the WiFi-connect-through-end-of-setup block**

Find:
```cpp
  WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());

  // Discard any messages sent while the bot was offline so they don't get
  // executed on startup - only messages sent after this point are handled.
  int flushedMessages = bot.getUpdates(bot.last_message_received + 1);
  while (flushedMessages) {
    feedWatchdog();
    flushedMessages = bot.getUpdates(bot.last_message_received + 1);
  }

  digitalWrite(ledPin, HIGH); // turn the LED on
  bot.sendMessage(MY_ID, "Bot is alive!", "");
  feedWatchdog();  //  watchdog timer feed
}
```
Replace with:
```cpp
  WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());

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

  digitalWrite(ledPin, HIGH); // turn the LED on
  bot.sendTo(MY_ID, "Bot is alive!");
  feedWatchdog();  //  watchdog timer feed
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "getUpdates\|bot.sendMessage(MY_ID\|last_message_received" WoL.ino`
Expected: no matches (all replaced by `getNewMessage`/`sendTo`).

Run: `grep -n "bot.begin\|bot.setTelegramToken\|bot.setUpdateTime\|bot.sendTo(MY_ID" WoL.ino`
Expected: all four present, in `setup()`.

---

### Task 4: Rewrite `handleNewMessages` into `handleNewMessage` for the new message API

**Files:**
- Modify: `WoL.ino` (the entire `handleNewMessages(int numNewMessages)` function)

**Interfaces:**
- Consumes: `TBMessage` (from `AsyncTelegram2.h`, fields: `sender.id` (`int64_t`), `text` (`String`), `chatId` (`int64_t`), `sender.firstName` (`String`)), `MY_ID` (numeric, Task 1), `bot.sendMessage(const TBMessage&, const String&)` (Task 2's `bot` object).
- Produces: `void handleNewMessage(TBMessage &msg)` — a single-message handler, replacing the old batch `handleNewMessages(int numNewMessages)`. Task 5's `loop()` calls this exact function name and signature.

This function now handles **one** message per call (matching `AsyncTelegram2`'s `getNewMessage()` API), so the old `for` loop over `bot.messages[i]` is gone — every `bot.messages[i].X` becomes `msg.X`, and every `bot.sendMessage(chat_id, text, "")` becomes `bot.sendMessage(msg, text)` (which replies to `msg`'s original chat automatically). The `/start` welcome text's bold markup changes from Markdown (`**text**`) to HTML (`<b>text</b>`) per the spec, since the bot's formatting style is now set to HTML (Task 3, Step 2).

- [ ] **Step 1: Replace the entire `handleNewMessages` function**

Find (the full function, from `void handleNewMessages(int numNewMessages){` through its closing `}`):
```cpp
void handleNewMessages(int numNewMessages){
  
  Serial.print("handleNewMessages ");
  Serial.println(numNewMessages);

  for (int i = 0; i < numNewMessages; i++)
  {
    Serial.println(bot.messages[i].from_id);
    if (bot.messages[i].from_id != MY_ID) continue;

    String chat_id = bot.messages[i].chat_id;
    String text = bot.messages[i].text;

    String from_name = bot.messages[i].from_name;
    if (from_name == "") from_name = "Guest";

    if (text == "/wol") {
      sendWOL();
      bot.sendMessage(chat_id, "WoL Packet sent!", "");
    } 
    else if (text == "/alive") {
      bot.sendMessage(chat_id, "yuuup!", "");
    } 
    else if (text == "/ping") {
      bot.sendMessage(chat_id, "Pinging PC....", "");
      bot.sendMessage(chat_id, pingPc(), "");
    } 
    else if (text == "/ledon") {
      digitalWrite(ledPin, LOW); // turn the LED on
      bot.sendMessage(chat_id, "Led is ON", "");
    } 
    else if (text == "/ledoff") {
      digitalWrite(ledPin, HIGH); // turn the LED off
      bot.sendMessage(chat_id, "Led is OFF", "");
    }
    else if (text == "/hwtog") {

      if(digitalRead(PWpin)){     
        bot.sendMessage(chat_id, "Powering On the PC thrugh HW...", "");
      }else{
        bot.sendMessage(chat_id, "Powering Off the PC thrugh HW...", "");
      }

      delay(500);
      digitalWrite(HWpin, LOW); 
      delay(500);
      digitalWrite(HWpin, HIGH); 

      delay(3000);

      if(!digitalRead(PWpin)){     
        bot.sendMessage(chat_id, "PC is now Powerd on", "");
      }else{
        bot.sendMessage(chat_id, "PC is now Powerd off", "");
      }
    }
    else if (text == "/pwstat") {
      if(!digitalRead(PWpin)){     
        bot.sendMessage(chat_id, "The PC is Powerd on", "");
      }else{
        bot.sendMessage(chat_id, "The PC is Powerd off", "");
      }
    } 
    else if (text == "/start") {
      String welcome = "Welcome to **PCman Bot**, " + from_name + ".\n";
      welcome += "This bot allows you to remotely control your computer using an ESP.\n\n";
      welcome += "Here are the available commands:\n";
      welcome += "/wol : Send a WOL Packet\n";
      welcome += "/alive : Check the bot status\n";
      welcome += "/ledon : Switch the Led ON\n";
      welcome += "/ledoff : Switch the Led OFF\n";
      welcome += "/pwstat : Check the PC's Power status\n";
      welcome += "/ping : Check the PC's network status\n";
      welcome += "/hwtog : Toggle the PC's HW power switch\n";

      bot.sendMessage(chat_id, welcome, "Markdown");
    }
  }
}
```

Replace with:
```cpp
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
  else if (text == "/ledon") {
    digitalWrite(ledPin, LOW); // turn the LED on
    bot.sendMessage(msg, "Led is ON");
  }
  else if (text == "/ledoff") {
    digitalWrite(ledPin, HIGH); // turn the LED off
    bot.sendMessage(msg, "Led is OFF");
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
    welcome += "This bot allows you to remotely control your computer using an ESP.\n\n";
    welcome += "Here are the available commands:\n";
    welcome += "/wol : Send a WOL Packet\n";
    welcome += "/alive : Check the bot status\n";
    welcome += "/ledon : Switch the Led ON\n";
    welcome += "/ledoff : Switch the Led OFF\n";
    welcome += "/pwstat : Check the PC's Power status\n";
    welcome += "/ping : Check the PC's network status\n";
    welcome += "/hwtog : Toggle the PC's HW power switch\n";

    bot.sendMessage(msg, welcome);
  }
}
```

- [ ] **Step 2: Verify**

Run: `grep -n "handleNewMessages\|handleNewMessage\b" WoL.ino`
Expected: `handleNewMessage` (singular) appears in the function definition; `handleNewMessages` (plural) has zero matches (Task 5 will add the call site using the singular name).

Run: `grep -n "chat_id\|from_id\|from_name = bot.messages\|\\*\\*PCman" WoL.ino`
Expected: no matches — all replaced with `msg.chatId`-implicit reply targeting, `msg.sender.id`, `msg.sender.firstName`, and HTML bold tags.

---

### Task 5: Update `loop()` to call `getNewMessage()` directly

**Files:**
- Modify: `WoL.ino` (the `loop()` function)
- Modify: `WoL.ino` (remove the now-unused `bot_lasttime` global declared near the top of the file)

**Interfaces:**
- Consumes: `handleNewMessage(TBMessage&)` (Task 4), `bot.getNewMessage(TBMessage&)` (library API).
- Produces: none consumed by later tasks — this is the last functional change in the migration.

`AsyncTelegram2` throttles its own outbound polling internally based on `setUpdateTime()` (already configured in Task 3), so the old manual `millis() - bot_lasttime > BOT_MTBS` gate and the `numNewMessages` batch loop are no longer needed — `getNewMessage()` can just be called unconditionally every `loop()` iteration.

- [ ] **Step 1: Remove the unused `bot_lasttime` declaration**

Find:
```cpp
unsigned long previousReset;
unsigned long bot_lasttime;          // last time messages' scan has been done
```
Replace with:
```cpp
unsigned long previousReset;
```

- [ ] **Step 2: Replace the `loop()` function body**

Find:
```cpp
void loop() {
  if (millis() - bot_lasttime > BOT_MTBS) {
    int numNewMessages = bot.getUpdates(bot.last_message_received + 1);

    while (numNewMessages) {
      Serial.println("got response");
      handleNewMessages(numNewMessages);
      numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    }
    bot_lasttime = millis();
  }

  if (millis() - previousReset > RESET_TIME) {
    ESP.restart();
  }

  delay(10);

  feedWatchdog();  // watchdog timer feed in main loop
}
```
Replace with:
```cpp
void loop() {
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

- [ ] **Step 3: Verify**

Run: `grep -n "bot_lasttime\|numNewMessages\|handleNewMessages(" WoL.ino`
Expected: no matches at all (fully removed).

Run: `grep -n "bot.getNewMessage(msg)" WoL.ino`
Expected: 2 matches (the flush loop in `setup()` from Task 3, and this one in `loop()`).

---

### Task 6: Update docs to reference AsyncTelegram2

**Files:**
- Modify: `README.md`
- Modify: `CLAUDE.md`

**Interfaces:** none (documentation only).

- [ ] **Step 1: Update `README.md`'s library list**

Find:
```markdown
1. Install the required libraries in your Arduino environment: `UniversalTelegramBot`, `WiFiUdp`/`WakeOnLan`, `ESPping` (used on ESP8266 only), plus the ESP8266 or ESP32 Arduino board package.
```
Replace with:
```markdown
1. Install the required libraries in your Arduino environment: `AsyncTelegram2`, `WiFiUdp`/`WakeOnLan`, `ESPping` (used on ESP8266 only), plus the ESP8266 or ESP32 Arduino board package.
```

- [ ] **Step 2: Update `CLAUDE.md`'s library list**

Find the line listing required libraries (currently mentions `UniversalTelegramBot`) and replace `UniversalTelegramBot` with `AsyncTelegram2` in that sentence. Also update any prose describing the bot object/polling model if it names `UniversalTelegramBot` specifically, to instead say `AsyncTelegram2`.

- [ ] **Step 3: Verify**

Run: `grep -rn "UniversalTelegramBot" README.md CLAUDE.md`
Expected: no matches.

---

### Task 7: Full read-through and handoff for manual multi-board testing

**Files:**
- Read only: `WoL.ino`, `secrets.h`, `secrets.h.example`

No code changes in this task — a consolidated self-check before handing the sketch to the user for real hardware testing, since there is no compiler available in this environment and the user is unfamiliar with this library.

- [ ] **Step 1: Read the full `WoL.ino` top-to-bottom**

Confirm:
- `AsyncTelegram2.h` is included; `UniversalTelegramBot.h` is not.
- `AsyncTelegram2 bot(secured_client);` is the only bot object declaration.
- The ESP8266 `X509List cert(telegram_cert);` line and the ESP32/C3 `secured_client.setCACert(telegram_cert);` line both reference `telegram_cert`, not `TELEGRAM_CERTIFICATE_ROOT`.
- `setup()` calls, in order: TLS cert setup (per-board), `WiFi.begin(...)`, the WiFi-connected wait loop, `WOL.calculateBroadcastAddress(...)`, `bot.setTelegramToken(BOT_TOKEN)`, `bot.setFormattingStyle(AsyncTelegram2::HTML)`, `bot.setUpdateTime(BOT_MTBS)`, `bot.begin()`, the flush loop, `bot.sendTo(MY_ID, "Bot is alive!")`.
- `handleNewMessage(TBMessage &msg)` exists (singular name) and every branch uses `bot.sendMessage(msg, ...)`.
- `loop()` calls `bot.getNewMessage(msg)` directly, with no leftover `bot_lasttime`/`numNewMessages` references.
- `/ping`'s implementation (the ESP-IDF `ping_sock` vs. `ESPping` branch) is untouched.

- [ ] **Step 2: Grep sweep for stray old identifiers**

```
grep -n "UniversalTelegramBot\|TELEGRAM_CERTIFICATE_ROOT\|chat_id\|from_id\|bot_lasttime\|numNewMessages\|handleNewMessages(" WoL.ino
```
Expected: no matches.

```
grep -n "MY_ID" secrets.h secrets.h.example
```
Expected: unquoted numeric literals only (Task 1).

- [ ] **Step 3: Hand off for manual hardware verification — do not attempt this yourself**

Report to the user that the code changes are complete, and ask them to:

1. Install the `AsyncTelegram2` library (by cotestatnt) in their Arduino environment — it isn't installed yet, since this is a new dependency.
2. Compile and flash ESP8266 and the ESP32-C3 Super Mini (plain ESP32 remains optional per existing project status).
3. Watch the Serial monitor (115200 baud) for: Wi-Fi connecting, the boot-backlog flush running silently (no unexpected command execution), and "Bot is alive!" arriving.
4. Exercise all 8 commands, paying particular attention to `/start` (confirm the bot name renders in **bold** via HTML rather than showing literal `<b>` tags — if it shows literal tags, the message was sent without HTML parse mode taking effect and should be reported back).
5. Re-test the pre-boot-backlog scenario specifically (send a command while the bot is off, then power on) to confirm it's still silently discarded, since the flush logic changed significantly for this library's async polling model.
6. Report back compiler errors verbatim if any board fails to build, and Serial output verbatim if boot or any command misbehaves.

Do not mark this task done until the user confirms testing results.

---

## Self-Review Notes

- **Spec coverage:** library selection/rationale (background, not a task), TLS reuse (Task 2/3), `MY_ID` type change (Task 1), polling loop simplification (Task 5), command handler migration incl. HTML formatting (Task 4), boot backlog flush carried forward (Task 3), docs updated (Task 6), manual multi-board test handoff (Task 7) — every spec section has a task.
- **Placeholder scan:** no TBD/TODO. CLAUDE.md's exact wording isn't quoted verbatim in Task 6 Step 2 since its current phrasing wasn't re-read line-by-line for this plan — but the instruction is concrete (replace the specific library name, update any prose naming it) and the verify step (Step 3 grep) catches whether it was missed, so this isn't a vague placeholder, it's a targeted find-and-replace with a hard verification gate.
- **Type/identifier consistency:** `handleNewMessage(TBMessage &msg)` (Task 4) matches the call site `handleNewMessage(msg)` in `loop()` (Task 5) exactly. `telegram_cert` is used consistently in both the `X509List` constructor (Task 2) and `setCACert()` call (Task 3) — no mismatch with the old `TELEGRAM_CERTIFICATE_ROOT` name. `MY_ID` is numeric everywhere it's compared (Task 1 defines it, Task 4 compares `msg.sender.id != MY_ID`, Task 3 uses it in `sendTo(MY_ID, ...)` which takes `int64_t`).
