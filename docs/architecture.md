# Architecture

Arduino-framework firmware for ESP8266, ESP32 and ESP32-C3. A Telegram bot lets one authorized user (`MY_ID`) control machines that can't be reached any other way: Wake-on-LAN, a relay on the power button, a GPIO power-sense line, ping, external IP, and OTA updates.

## Layout

| Path | What lives there |
|---|---|
| `src/` | Firmware. Arduino-dependent code, flat, one responsibility per file. |
| `lib/core/` | Board-independent logic in plain C++ (`std::string`, no Arduino headers). Compiled into the firmware and into the native tests. |
| `test/` | Native unit tests (Unity) for `lib/core/`. |
| `legacy/WoL/` | The original Arduino IDE sketch, frozen. Not built by PlatformIO. Do not change it. |
| `docs/superpowers/` | Dated design specs and plans. Historical, except the newest plan, which is the agreed roadmap. |

**Rule for new code:** anything that can be decided without touching hardware or the network (parsing, validation, formatting, state machines) goes in `lib/core/` with a test. `src/` holds only the thin layer that talks to pins, Wi-Fi, NVS and Telegram.

## Board scope

All three boards run the core bot (Telegram, WOL, relay/GPIO, ping, external IP, uptime, OTA).

The **device registry** (`devices.*`, `arp.*`, `scan.*` and `/scan`, `/add`, `/devices`, `/remove`, `/select`) is **ESP32/ESP32-C3 only**. It depends on NVS (`Preferences`) and lwIP/ESP-NETIF internals that ESP8266's older lwIP fork doesn't share. ESP8266 keeps the hardcoded `PC_IP`/`MAC_ADDR` from `secrets.h`.

Every ESP32-only file has its **entire body** wrapped in `#if defined(ARDUINO_ARCH_ESP32)`. Any code calling into one of them must be wrapped the same way, or the ESP8266 build fails to link.

## `src/` files

Every `.cpp` carries its own complete includes.

| File | Responsibility |
|---|---|
| `main.cpp` | Board include block; `setup()`/`loop()` as orchestration only. No command or feature logic. |
| `secrets.h` / `secrets.h.example` | Wi-Fi credentials, bot token, user ID, and the ESP8266 fallback MAC/IP. `src/secrets.h` is gitignored. |
| `config.h` | Per-board pin assignments and shared timing constants. |
| `globals.h` | `extern` for `WOL`, the one object shared across files without a single obvious owner. |
| `watchdog.h` | `initWatchdog()`/`feedWatchdog()`, header-only, board-conditional, and version-branched for arduino-esp32 core 2.x vs 3.x. |
| `telegram_bot.*` | Owns `bot`, `secured_client` and the ESP8266-only `cert`. `setupTelegramBot()` does TLS setup, bot init and the boot-time backlog flush. |
| `ota.*` | `setupOTA()`/`handleOTA()`/`triggerOTA()`. The OTA window state is private to this file. |
| `send_wol.*` | `sendWOL(const char* mac)`. Takes the MAC as a parameter. |
| `pc_ping.*` | `pingPc(IPAddress)`. ESP8266 uses `ESPping`; ESP32/C3 use ESP-IDF's `ping_sock` directly. Named `pc_ping` because a `ping.h` in `src/` shadows the ESP8266 SDK's own `<ping.h>`. |
| `external_ip.*` | `getExternalIP()`. One STUN exchange over UDP (Google, then Cloudflare as fallback); packet build/parse is `core/stun`. No TLS on purpose: no certificate to expire, little memory. Replaced plain HTTP to ipify, which ISPs can hijack (see platform notes). |
| `uptime.*` | Thin wrapper over `core::formatUptime()`. |
| `devices.*` | ESP32/C3. NVS device registry. Slot-indexed keys (`dev0_name`, `dev0_ip`, …) because **NVS keys are capped at 15 characters**. |
| `arp.*` | ESP32/C3. MAC↔IP via lwIP `etharp_request`/`etharp_find_addr`. See [platform-notes.md](platform-notes.md) for the locking rule. |
| `scan.*` | ESP32/C3. Batched ARP sweep (`SCAN_BATCH_SIZE` per batch, since lwIP's ARP table is small). `scanNetwork()` and `findIPByMAC()` share `batchedArpScan()`. |
| `commands.*` | `handleNewMessage()`: the command dispatch chain and `/start` help text. |

## Conventions that span files

- **One loop, one watchdog.** Everything runs synchronously on `loop()` under an 8-second watchdog. A command handler blocks the loop while it runs, so any wait that could approach 8 s must have a deadline and call `feedWatchdog()` inside its loop. See `pc_ping.cpp`, `external_ip.cpp`, `scan.cpp` and the backlog flush in `telegram_bot.cpp` for the pattern.
- **Boot runs under a longer watchdog.** `initWatchdog()` arms `WDT_BOOT_TIMEOUT_S` (60 s) because `bot.begin()` is a blocking TLS connect that can't be fed from outside; `armRunWatchdog()` at the end of `setup()` tightens it to `WDT_RUN_TIMEOUT_S` (8 s). The Wi-Fi wait feeds the watchdog and restarts the chip after `WIFI_BOOT_TIMEOUT` with no connection. ESP8266's watchdog period is fixed, so these two timeouts apply to ESP32/C3 only.
- **Self-restart every 10 hours** (`RESET_TIME` in `config.h`). Anything that must survive lives in NVS. RAM-only state (the OTA window, scan results) is expected to be lost.
- **Command dispatch** is one `if`/`else if` chain on exact string equality. Commands with arguments use `text == "/cmd" || text.startsWith("/cmd ")`. The ESP32-only commands sit in an `#if` block in the *middle* of the chain, so the branches around it must stay valid on both platforms. Adding a command touches three places: the chain, the `/start` help text (which has its own matching `#if`), and `README.md`.
- **Pin polarity:** `ledPin` is active LOW. `HWpin` idles HIGH and is pulsed LOW. `PWpin` reads LOW when the machine is **on**.
- **`config.h` checks `CONFIG_IDF_TARGET_ESP32C3` before `ARDUINO_ARCH_ESP32`.** The C3 defines both, so order matters.
- **Scanning assumes a /24** and varies only the last octet. `/scan` defaults to `.1`–`.50`. `findIPByMAC()` sweeps `.1`–`.254` and stops at the first match (worst case about 10 s, watchdog fed).
- **Strings cross the `lib/core` boundary as `std::string`.** Convert at the call site: `core::fn(arduinoString.c_str())` in, `String(result.c_str())` out.
