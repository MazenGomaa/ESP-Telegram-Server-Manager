# Design: Migrate to AsyncTelegram2 (Phase 1 of feature development)

Date: 2026-07-05

## Context

This is Phase 1 of a three-phase feature roadmap for the WoL Telegram bot (Phase 2: external IP command, Phase 3: NVS-backed device registry with network scanning/ARP). Each phase is its own spec/plan/implementation cycle, with hardware testing on real boards between phases before moving on.

The current bot uses `UniversalTelegramBot`, which works (after the multi-board port and bug fixes documented in `docs/superpowers/specs/2026-07-04-esp32-port-design.md`) but calls deprecated ArduinoJson APIs (`DynamicJsonDocument`, `.containsKey()`), producing compiler warnings on every build. The user wants to move to a better-maintained library, partly to clear the warnings and partly because Phase 3's planned interactive flows (scan results, add-device commands) will benefit from a library with solid inline-keyboard/callback-query support. The user previously attempted a library switch and hit bootloops on ESP32/ESP32-C3 — this migration must not repeat that.

## Library selection

Three candidates were evaluated:

- **CTBot** — ruled out. Requires ArduinoJson ≤ 6.19.4; the project currently has ArduinoJson v7.4.3 installed, so CTBot would likely fail to compile without a downgrade. Also has 42 open issues, including RAM-exhaustion and reboot reports.
- **AsyncTelegram2** (cotestatnt) — **selected**. Actively maintained (latest release April 2026), explicitly supports ArduinoJson v7 (conditional compilation on `ARDUINOJSON_VERSION_MAJOR`), and is "hardware-independent": its constructor takes a `Client&` reference, so it has no board-specific networking code of its own — our existing per-board TLS setup (`setTrustAnchors(&cert)` on ESP8266, `setCACert(...)` on ESP32/C3) is passed straight in, unchanged. All of its historical crash/bootloop issues on GitHub are closed. Its HTTP traffic goes through the normal `Client`/socket layer rather than raw lwIP calls, so it isn't exposed to the class of TCPIP-core-lock bug that caused the `/ping` crash in the previous phase.
- **UniversalTelegramBot (status quo)** — rejected as an option per the user's explicit goal of moving to a better-maintained library, but was the fallback if the migration proved too risky.

**Security note:** AsyncTelegram2 offers an optional `enableInsecureFallback()` mode (retries without certificate validation if the TLS handshake fails). This will **not** be enabled — strict TLS validation stays in place on all boards, matching current behavior.

## Migration changes

**Object construction** (`WoL.ino`, replacing the current `UniversalTelegramBot bot(...)` global):
```cpp
AsyncTelegram2 bot(secured_client);
```
No per-board branching needed here — the existing `#if defined(ESP8266)` / `#elif defined(ARDUINO_ARCH_ESP32)` TLS cert setup in `setup()` is unchanged; only the object type changes.

**Setup:** add `bot.setTelegramToken(BOT_TOKEN)`, `bot.setUpdateTime(BOT_MTBS)`, and `bot.begin()` in place of the implicit token-passing constructor UniversalTelegramBot used.

**`MY_ID` type change:** currently a string macro (`"<your-telegram-user-id>"`) compared against `String from_id`. AsyncTelegram2's `TBMessage.sender.id` is `int64_t`, so `MY_ID` becomes a numeric macro (`<your-telegram-user-id>`, no quotes) in `secrets.h` and `secrets.h.example`, and the auth check becomes `msg.sender.id != MY_ID` (integer comparison) instead of a string comparison.

**Polling loop** (`loop()`): replaces the `numNewMessages`/nested-while pattern with:
```cpp
TBMessage msg;
if (bot.getNewMessage(msg)) {
  handleNewMessage(msg);
}
```
This is simpler than today's code — AsyncTelegram2 returns one message per call rather than a batch count, and internally manages its own polling cadence via `setUpdateTime()`.

**Command handling** (`handleNewMessages` → renamed `handleNewMessage`, singular): every `bot.sendMessage(chat_id, text, "")` call becomes `bot.sendMessage(msg, text)` (implicitly replies to `msg.chatId`); the boot announcement becomes `bot.sendTo(MY_ID, "Bot is alive!")`. The `/start` command's welcome text switches from legacy Markdown (`**bold**`) to HTML (`<b>bold</b>`) to match AsyncTelegram2's default `isHTMLenabled = true` formatting, keeping the same visual result.

**Boot backlog flush (carried forward from Phase 0):** AsyncTelegram2 uses the same Telegram `offset`-based update mechanism internally as UniversalTelegramBot did, and its internal offset counter (`m_lastUpdateId`) starts at 0 just like before — so without a fix, the same bug we already solved once (stale pre-boot messages executing on startup) would resurface. The fix is ported forward: in `setup()`, after `bot.begin()` succeeds, drain messages in a loop —
```cpp
TBMessage flushMsg;
while (bot.getNewMessage(flushMsg)) {
  feedWatchdog();
}
```
— discarding every result without calling the command handler, before the "Bot is alive!" announcement and before `loop()` starts processing commands normally.

**Unaffected:** the `/ping` implementation (per-board ESP-IDF `ping_sock` vs. `ESPping`), Wake-on-LAN, relay/LED/power-sense GPIO logic, watchdog handling, and the `config.h`/`secrets.h` split are all untouched by this migration — the change is scoped entirely to the Telegram transport layer.

## Testing / verification plan

No automated tests exist for this project (single Arduino sketch, manual hardware verification only, per `CLAUDE.md`). Verification, performed by the user (not this agent — no `arduino-cli` in this environment):

1. Compile for ESP8266 and ESP32-C3 (plain ESP32 remains optional/untested per the existing project status).
2. Confirm boot sequence: Wi-Fi connects, TLS/bot connection succeeds (`bot.begin()` returns true), backlog flush runs without executing any stale commands, "Bot is alive!" arrives.
3. Exercise all 8 commands (`/start`, `/alive`, `/wol`, `/ping`, `/ledon`, `/ledoff`, `/hwtog`, `/pwstat`) and confirm responses match current behavior, including the `/start` welcome text rendering with bold formatting intact.
4. Specifically re-test the pre-boot-backlog scenario (send a command while powered off, then boot) to confirm it's still silently discarded.

## Out of scope

- Inline keyboards / callback queries — the library supports them (useful for Phase 3), but Phase 1 only does a drop-in transport migration; no UI/UX changes to existing commands.
- Any change to Wake-on-LAN, ping, GPIO, watchdog, or secrets/config handling.
- Testing plain ESP32 (non-C3) — remains optional/deferred per existing project status.
