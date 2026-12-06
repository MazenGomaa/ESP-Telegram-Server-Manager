# Architecture

Arduino-framework firmware for ESP32, ESP32-C3 and ESP8266. A Telegram bot lets one authorized user (`MY_ID`) control machines that can't be reached any other way: power channels (a relay plus a sense line each; five on ESP32/C3, four on ESP8266), Wake-on-LAN, ping, a saved device registry with network scanning, external IP, and OTA updates.

## Layout

| Path | What lives there |
|---|---|
| `src/` | Firmware. Arduino-dependent code, flat, one responsibility per file. |
| `lib/core/` | Board-independent logic in plain C++ (`std::string`, no Arduino headers). Compiled into the firmware and into the native tests. |
| `lib/AsyncTelegram2/` | Third-party Telegram library (2.3.4, MIT), vendored because of a local fix marked `PATCHED`. See [platform-notes.md](platform-notes.md). |
| `test/` | Native unit tests (Unity) for `lib/core/`. |
| `legacy/WoL/` | The original Arduino IDE sketch, frozen. Not built by PlatformIO. Do not change it. It still has the weaknesses fixed in the new firmware (boot under an 8 s watchdog, blocking burst scan, plain-HTTP `/extip`). |
| `docs/superpowers/` | Dated design specs and plans. Historical, except the newest plan, which is the agreed roadmap. |

**Rule for new code:** anything that can be decided without touching hardware or the network (parsing, validation, formatting, state machines) goes in `lib/core/` with a test. `src/` holds only the thin layer that talks to pins, Wi-Fi, NVS and Telegram.

## Board scope

All three boards run the same command set: the core bot (Telegram, WOL, ping, external IP, uptime, OTA, `/restart`, `/help`), the **power channels** (`channels_hw.*`, `core/channels`, `/on`, `/off`, `/tog`, `/pwstat`, `/bind`, `/unbind`) and the **device registry** (`devices.*`, `arp.*`, `scan.*`, `/scan`, `/add`, `/devices`, `/remove`, `/select`). `CHANNEL_COUNT` in `config.h` is 5 on ESP32/C3 and 4 on ESP8266, and every channel range in replies comes from it.

The registry is shared code over two board layers: on ESP32/C3, `Preferences` is NVS; on ESP8266, `file_prefs.*` provides a `Preferences` stand-in on LittleFS. `arp.cpp` finds the station interface and takes the lwIP lock differently per board (see platform notes).

What stays board-specific in `commands.cpp`: `BOARD_NAME`, `resetReasonText()` and the pin snapshot in `/version`. ESP32-only code, such as pad hold, stays inside `#if defined(ARDUINO_ARCH_ESP32)`, and any code calling into it must be wrapped the same way, or the ESP8266 build fails to link.

## `src/` files

Every `.cpp` carries its own complete includes.

| File | Responsibility |
|---|---|
| `main.cpp` | Board include block; `setup()`/`loop()` as orchestration only. No command or feature logic. `loop()` prints one timing line per handled message to Serial. |
| `secrets.h` / `secrets.h.example` | Wi-Fi credentials, bot token and user ID. `src/secrets.h` is gitignored. |
| `config.h` | Per-board pin assignments and shared timing constants. |
| `lib/core/src/core/*` | `channels` (power-channel behaviour), `sweep` (scan pacing), `stun` (external IP packets), `text` (validation, escaping, word splitting, scan-range parsing), `kvtext` (the ESP8266 registry's file format: escaped `key=value` lines), `pollpause` (which commands fall inside a scan's polling pause), `msgage` (whether a message is too old to run, and its age in words), `uptime`. Each has a test under `test/`. |
| `watchdog.h` | `initWatchdog()`/`feedWatchdog()`, header-only, board-conditional, and version-branched for arduino-esp32 core 2.x vs 3.x. |
| `telegram_bot.*` | Owns `bot`, `secured_client` and the ESP8266-only `cert`. `setupTelegramBot()` does TLS setup, bot init and the boot-time backlog flush. |
| `ota.*` | `setupOTA()`/`handleOTA()`/`triggerOTA()`. The OTA window state is private to this file. |
| `send_wol.*` | Owns the WakeOnLan object. `setupWol()` works out the broadcast address once Wi-Fi is up; `sendWOL(const char* mac)` sends the packet. |
| `pc_ping.*` | `pingPc(IPAddress)`. ESP8266 uses `ESPping`; ESP32/C3 use ESP-IDF's `ping_sock` directly. Named `pc_ping` because a `ping.h` in `src/` shadows the ESP8266 SDK's own `<ping.h>`. |
| `external_ip.*` | `getExternalIP()`. One STUN exchange over UDP (Google, then Cloudflare as fallback); packet build/parse is `core/stun`. No TLS on purpose: no certificate to expire, little memory. Replaced plain HTTP to ipify, which ISPs can hijack (see platform notes). |
| `devices.*` | All boards. Device registry over `Preferences`. Slot-indexed keys (`dev0_name`, `dev0_ip`, …) because **NVS keys are capped at 15 characters**. |
| `file_prefs.*` | ESP8266 only. `FilePrefs`, typedef'd to `Preferences`: the subset `devices.cpp` uses. One LittleFS file per namespace, `/<ns>.kv`, read at `begin()`, written once at `end()` if changed, via a `.tmp` file renamed over the old one. |
| `arp.*` | All boards. MAC↔IP via lwIP `etharp_request`/`etharp_find_addr`. See [platform-notes.md](platform-notes.md) for the locking rule and the ESP8266 interface lookup. |
| `scan.*` | All boards. Background ARP sweep. `startScan()` only sets a job up; `handleScan()`, called on every pass of `loop()`, sends one request at a time and collects answers, then calls the job's completion callback. Pacing is `core::PacedSweep` (`lib/core/src/core/sweep`). A scan keeps its result (RAM only) for `/add <name> #<row>` and `/add <name> <mac>`, which looks the MAC up there and never scans. Only one job runs at a time. Do not send requests in bursts; see platform notes. |
| `channels_hw.*` | All boards. The only code that touches relay and sense pins. Builds the `core::ChannelConfig` table from the `config.h` arrays and implements `core::IChannelIo` (pins, waits, clock) and `core::IChannelStore`: on ESP32/C3 one byte per supply channel, keys `en1`–`en5` in NVS namespace `channels`; on ESP8266 the `EEPROM` flash sector, a marker byte then one byte per channel. Pad hold and the boot pin snapshot are ESP32/C3 only. All behaviour is in `lib/core/src/core/channels`. |
| `commands.*` | `handleNewMessage()`: the command dispatch chain, the `/start` greeting and `helpText()` for `/help`. Also the callbacks that report a finished background scan. |

## Power channels

- **`core::Channels` decides everything**: what `/on`, `/off`, `/off -f` and `/tog` do on a button vs a supply channel, the cooldown, and what to restore at boot. It is fully covered by `test/test_channels`. Change behaviour there, with a test, never in `channels_hw.cpp` or `commands.cpp`.
- **`setupChannels()` is the first call in `setup()`**, before the watchdog, Serial or Wi-Fi, so relay pins reach their correct level as early as possible after a reset.
- **Wiring is compile-time.** `config.h` holds the pin arrays (`-1` = that half of the channel is absent) and, per channel, `CHANNEL_WIRING`, `RELAY_ACTIVE`, `SENSE_ACTIVE` and `SUPPLY_NC`. There are no run-time channel settings. Channel numbers are never renumbered.
- **State belongs to the channel, not to a device.** The device registry only stores which channel a name is bound to (`devN_ch`). Removing or unbinding a device must never move a relay.
- **Targets:** an explicit target (channel number or bound device name) always wins. Without one, `/on`, `/off` and `/tog` use the selected device's channel, and refuse if there is no selection or it has no channel. `/off -f` always requires an explicit target. A bare `/pwstat` lists all channels.
- **ESP8266 differences:** four channels, no sense pins assigned by default. It has no pad hold, so an energised relay drops at every reset until `setupChannels()` restores it. The commands, names and selection work as on the other boards.

## Conventions that span files

- **One loop, one watchdog.** Everything runs on `loop()` under a 30-second watchdog (`WDT_RUN_TIMEOUT_S`; ESP8266's is fixed at 8 s). The timeout is that long only because one library call, a Telegram reconnect, can block for up to about 15 s and can't be fed from outside; see platform notes. Our own code must not lean on it: a command handler blocks the loop while it runs, so any wait of more than a second or two must have a deadline and call `feedWatchdog()` inside its loop (see `pc_ping.cpp`, `external_ip.cpp` and the backlog flush in `telegram_bot.cpp`). Work that takes longer than a few seconds should not block at all: make it a job that `loop()` advances, as `scan.cpp` does.
- **Boot runs under a longer watchdog.** `initWatchdog()` arms `WDT_BOOT_TIMEOUT_S` (60 s) because `bot.begin()` is a blocking TLS connect that can't be fed from outside; `armRunWatchdog()` at the end of `setup()` tightens it to `WDT_RUN_TIMEOUT_S` (30 s). The Wi-Fi wait feeds the watchdog, re-issues the join every `WIFI_RETRY_MS`, and restarts the chip only after `WIFI_BOOT_RESTART_MS` with no connection. ESP8266's watchdog period is fixed, so these two timeouts apply to ESP32/C3 only.
- **Self-restart every 10 hours** (`RESET_TIME` in `config.h`). Anything that must survive lives in flash: NVS on ESP32/C3, EEPROM (channels) and LittleFS (devices) on ESP8266. RAM-only state (the OTA window, the last `/scan` list used by `/add <name> #<row>`) is expected to be lost. Relay pins are latched with pad hold across the restart (see platform notes).
- **Command dispatch** is one `if`/`else if` chain. Commands without arguments match the whole text exactly; commands with arguments match the first word (`cmd`) and read `args` from `core::splitWords()`. The chain is the same on every board. Adding a command touches four places: the chain, `helpText()`, the user manual in `README.md`, and the BotFather command list in the README's setup steps. An unrecognised `/command` falls through to the final branch and gets an "Unknown command" reply.
- **Long replies go through `sendLong()`**, which splits on line boundaries below Telegram's 4096-character limit. **Lists are plain lines, never padded columns**: fields on one line are separated by ` | ` (`SEP`), and multi-field entries such as `/pwstat` and `/devices` use two lines with a blank line between entries, and bold for the row number and for `ON`. A `<pre>` table was tried and dropped, because Telegram clients don't all render code blocks in a fixed-width font (seen on the owner's phone), so padding does not align.
- **Pin polarity:** `ledPin` is active LOW. Relay and sense polarity are per-channel constants in `config.h` (currently all active LOW: relays idle HIGH, sense reads LOW when the machine is **on**).
- **`config.h` checks `CONFIG_IDF_TARGET_ESP32C3` before `ARDUINO_ARCH_ESP32`.** The C3 defines both, so order matters.
- **Scanning assumes a /24** and varies only the last octet. `/scan` defaults to `.1`–`.50` (about 8 s); the full range takes about 39 s. It doesn't block `loop()`: the command replies at once and the result is sent to the owner with `bot.sendTo(MY_ID, ...)` when the job ends. **While a scan job runs, Telegram is not polled** (`updatePollPause()` in `main.cpp`, window logic in `core/pollpause`), and commands sent during it are discarded by their Telegram send time. The pause lasts `POLL_RESUME_DELAY_MS` past the end of the job, so the answer to the result is read before polling resumes. See platform notes for why.
- **Strings cross the `lib/core` boundary as `std::string`.** Convert at the call site: `core::fn(arduinoString.c_str())` in, `String(result.c_str())` out.
