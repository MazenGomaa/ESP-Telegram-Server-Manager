# Design: Port WoL bot to ESP32 / ESP32-C3 + secrets/config split

Date: 2026-07-04

## Context

`WoL.ino` is a Telegram bot running on an ESP8266 that remotely controls a PC (Wake-on-LAN,
physical power-switch relay toggle, power-state/network reachability checks). The device
controls a completely remote and isolated server, so the firmware needs to run reliably on
whatever board is on hand, and secrets currently hardcoded in the sketch (Wi-Fi password,
live Telegram bot token, Telegram user ID) need to move out of the main source file.

## Goals

- Support building the same sketch for ESP8266, ESP32, and ESP32-C3, with **no functional/behavioral
  changes** — same Telegram commands, same relay/LED/ping logic, same timing.
- Move all secrets (Wi-Fi credentials, bot token, Telegram user ID, target MAC address, target IP)
  into a `secrets.h` file, kept out of version control.
- Move non-secret but device-specific configuration (GPIO pin assignments, timing constants) into
  a `config.h` file.

## Non-goals

- OTA (over-the-air) firmware updates — explicitly deferred to a future project.
- Dropping ESP8266 support — all three boards must keep working from one codebase.
- Any change to bot command behavior, message text, or control flow.

## Library compatibility (verified)

All three third-party libraries used by the sketch officially support ESP32 and ESP32-C3 in
addition to ESP8266, so none need to be replaced:

- `UniversalTelegramBot` — confirmed working on ESP32-C3 by upstream issue tracker.
- `WakeOnLan` (a7md0) — documented support for ESP8266 & ESP32 boards, including C3 variants.
- `ESPping` — ESP32 port of the original ESP8266Ping library, same API surface.

## Platform API differences that require conditional compilation

Three places in the sketch touch platform-specific APIs and differ between ESP8266 and
ESP32/ESP32-C3 (ESP32 and ESP32-C3 share the same APIs here — only ESP8266 differs):

1. **WiFi header** — `#include <ESP8266WiFi.h>` (ESP8266) vs `#include <WiFi.h>` (ESP32/C3).
2. **TLS root certificate setup** — ESP8266's BearSSL stack needs
   `X509List cert(TELEGRAM_CERTIFICATE_ROOT); secured_client.setTrustAnchors(&cert);`, while
   ESP32/C3 use `secured_client.setCACert(TELEGRAM_CERTIFICATE_ROOT);` directly.
3. **Watchdog timer** — ESP8266 uses `ESP.wdtEnable(WDTO_8S)` / `ESP.wdtFeed()`. ESP32/C3 use the
   task watchdog API (`esp_task_wdt_init(...)` / `esp_task_wdt_add(NULL)` / `esp_task_wdt_reset()`).

All other logic (command parsing in `handleNewMessages`, `sendWOL()`, `pingPc()`, the relay pulse
in `/hwtog`) is already board-agnostic and needs no changes.

Per your decision, these differences are handled as **inline `#if defined(...)` blocks directly in
`WoL.ino`** at the three call sites above (top-of-file include, inside `setup()` for cert setup and
watchdog init, and at both `ESP.wdtFeed()`/`esp_task_wdt_reset()` call sites in `setup()`/`loop()`).
No separate board-abstraction header is introduced.

Board detection uses the standard Arduino core defines:
- `#if defined(ESP8266)`
- `#elif defined(ARDUINO_ARCH_ESP32) && !defined(CONFIG_IDF_TARGET_ESP32C3)` (plain ESP32)
- `#elif defined(CONFIG_IDF_TARGET_ESP32C3)` (ESP32-C3)

## File layout

```
WoL.ino             — bot logic, setup()/loop(), command handling (unchanged behavior)
config.h            — pin assignments (per board) + timing constants, checked into git
secrets.h           — Wi-Fi creds, bot token, Telegram user ID, MAC, PC IP — gitignored
secrets.h.example   — checked-in template with placeholder values, for repo hygiene
.gitignore          — excludes secrets.h
```

`config.h` replaces the current pin/timing `#define`s at the top of `WoL.ino`, using per-board
`#if` blocks to define `LED_PIN`, `HW_PIN`, `PW_PIN` plus board-agnostic `BOT_MTBS` and
`RESET_TIME`. `secrets.h` replaces `SECRET_SSID`, `SECRET_PASS`, `BOT_TOKEN`, `MY_ID`, `MAC_ADDR`,
`PC_IP`. `WoL.ino` includes both headers.

## Pin mapping

Original ESP8266 pins (GPIO2 LED, GPIO4 power-sense, GPIO5 relay) don't map safely onto
ESP32-C3, whose GPIO2 is a strapping pin. Approved per-board mapping, defined in `config.h`:

| Role | ESP8266 | ESP32 | ESP32-C3 |
|---|---|---|---|
| `LED_PIN` | 2 | 2 | 8 |
| `HW_PIN` | 5 | 5 | 4 |
| `PW_PIN` | 4 | 18 | 5 |

Physical rewiring is required when moving the relay/power-sense wiring to an ESP32 or
ESP32-C3 board to match this table.

## Error handling

No behavioral error-handling changes. The watchdog safeguard (reset if the main loop stalls) and
periodic self-restart (`RESET_TIME`) are preserved as-is, just re-implemented against each
platform's native watchdog API as described above.

## Testing / verification plan

There is no automated test harness for this project (single Arduino sketch, no CI). Verification
stays manual, repeated for all three boards:

1. `arduino-cli compile --fqbn <board-fqbn> WoL.ino` succeeds with no warnings related to the
   conditional blocks.
2. Flash each board and confirm over Serial (115200 baud) that Wi-Fi connects, NTP time syncs, the
   Telegram "Bot is alive!" startup message is received, and the watchdog doesn't spuriously reset
   the board during idle operation.
3. Exercise every bot command (`/wol`, `/alive`, `/ping`, `/ledon`, `/ledoff`, `/hwtog`, `/pwstat`,
   `/start`) once per board and confirm identical responses/behavior to the current ESP8266
   baseline.

Target FQBNs to be confirmed during implementation (e.g. `esp32:esp32:esp32dev` and
`esp32:esp32:esp32c3`), depending on the exact dev boards being used.
