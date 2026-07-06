# Design: Multi-file refactor (Phase 3 prep)

Date: 2026-07-06

## Context

`WoL.ino` has grown to ~390 lines across the port to ESP8266/ESP32/ESP32-C3, the AsyncTelegram2 migration, and the `/extip`, `/uptime`, and `/ota` additions. Before starting Phase 3 (an NVS-backed device registry with network scanning and ARP resolution — a meaningfully larger subsystem), the user asked to split the sketch into multiple smaller files for clean architecture, so Phase 3's new code has a sensible place to land instead of growing one file further.

This is a **pure reorganization** — no behavior change. Verification is the same manual hardware pass used for every other phase (both boards, all commands).

## Arduino multi-file mechanics

Arduino sketches support splitting code across multiple `.h`/`.cpp` files in the same sketch folder — both the Arduino IDE and `arduino-cli` compile and link every `.cpp`/`.ino` file in the folder together. This is the idiomatic approach for a sketch this size, as opposed to multiple `.ino` files (which have less predictable concatenation-order rules and auto-generated-prototype quirks) or one giant file.

## Module breakdown

| File | Responsibility | Depends on |
|---|---|---|
| `WoL.ino` | Board/platform includes (the `#if defined(ESP8266)`/`#elif defined(ARDUINO_ARCH_ESP32)` block); `setup()`/`loop()` as short orchestration, calling into the modules below | all modules |
| `globals.h` | `extern` declarations for objects/state shared across modules: `bot`, `secured_client`, `WOL`, `previousReset` | — |
| `watchdog.h` | `initWatchdog()`, `feedWatchdog()` — both stay `inline`, header-only (no `.cpp` needed, matching the existing `feedWatchdog()` which is already `inline`) | — |
| `telegram_bot.h` / `telegram_bot.cpp` | Owns the actual definitions of `bot`, `secured_client`, and the ESP8266-only `cert` (`X509List`). `setupTelegramBot()` does the TLS cert setup (board-conditional), token/formatting/update-time/`begin()`, and the boot-backlog flush loop | `globals.h`, `watchdog.h`, `secrets.h`, `config.h` |
| `ota.h` / `ota.cpp` | `setupOTA()` (called once from `setup()`, wires the four `ArduinoOTA` callbacks and calls `begin()`), `handleOTA()` (called from `loop()`, services `ArduinoOTA.handle()` only inside the active window), `triggerOTA()` (called by the `/ota` command handler to open the window). The window state (`otaActive`/`otaWindowEnd`) becomes **private** (`static`) to `ota.cpp` instead of global — a real encapsulation improvement, not just a move | `globals.h`, `watchdog.h`, `config.h`, `secrets.h` |
| `send_wol.h` / `send_wol.cpp` | `sendWOL()` | `globals.h`, `secrets.h`, `config.h` |
| `ping.h` / `ping.cpp` | `pingPc()`, plus the ESP32-only ping callbacks and their `static` state | `watchdog.h`, `secrets.h`, `config.h` |
| `external_ip.h` / `external_ip.cpp` | `getExternalIP()` | `watchdog.h` |
| `uptime.h` / `uptime.cpp` | `formatUptime()` | — |
| `commands.h` / `commands.cpp` | `handleNewMessage()` — the full command dispatch chain and the `/start` help text | `globals.h`, `send_wol.h`, `ping.h`, `external_ip.h`, `uptime.h`, `ota.h`, `secrets.h`, `config.h` |
| `config.h`, `secrets.h`, `secrets.h.example` | Unchanged | — |

**Shared-state pattern:** objects needed by more than one module (`bot`, `secured_client`, `WOL`, `previousReset`) are declared `extern` in `globals.h` and defined exactly once — `bot`/`secured_client` in `telegram_bot.cpp` (since that module owns their setup), `WOL`/`previousReset` in `WoL.ino`. Every module that needs them includes `globals.h`.

**OTA state encapsulation:** currently `otaActive`/`otaWindowEnd` are global variables that `WoL.ino`'s `loop()` and `handleNewMessage`'s `/ota` branch both touch directly. After the refactor, they become `static` variables inside `ota.cpp`, only reachable through `triggerOTA()` and `handleOTA()` — external code no longer needs to know this state exists, only that OTA can be triggered and must be serviced each loop.

## What does NOT change

- No command's behavior, reply text, or timing changes.
- `config.h`/`secrets.h`/`secrets.h.example` stay exactly as they are — already appropriately separated from `WoL.ino`.
- The per-board `#if defined(...)` conditional logic inside `pingPc()`, the TLS cert setup, and the watchdog init/feed all move to their new files verbatim — no logic changes, just relocation.
- Pin/timing constants (`config.h`) and secrets (`secrets.h`) are consumed by the new files exactly as `WoL.ino` consumed them before.

## Testing / verification plan

No automated tests exist for this project (single Arduino sketch spread across multiple files, still no test harness). Verification, performed by the user (not this agent — no `arduino-cli` in this environment):

1. Compile for ESP8266 and ESP32-C3 (plain ESP32 remains optional/untested, per existing project status).
2. Exercise every command (`/wol`, `/alive`, `/ping`, `/extip`, `/uptime`, `/ledon`, `/ledoff`, `/ota`, `/hwtog`, `/pwstat`, `/start`) and confirm identical behavior to before the refactor — this is the key regression check, since a pure reorganization should be invisible from the bot's behavior.
3. Confirm the boot sequence (Wi-Fi connect, backlog flush, "Bot is alive!") and the periodic safety restart are unaffected.
4. Confirm `/ota` still opens a working 5-minute OTA window with the same notification behavior as before.

## Out of scope

- Phase 3 itself (NVS device registry, network scan, ARP) — a separate, later spec/plan cycle. This refactor only prepares the file structure for it.
- Any behavior change, however small — if hardware testing reveals a difference from pre-refactor behavior, that's a bug in the refactor, not an intentional change.
