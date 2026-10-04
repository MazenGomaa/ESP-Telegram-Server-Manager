# ESP Remote Server Manager

> **Note:** This project was built by [Claude](https://claude.com/claude-code) (Anthropic's Claude Code), working iteratively with the project owner across design, implementation, review, and fixes.

A Telegram bot running on an ESP8266, ESP32, or ESP32-C3 that remotely controls a PC over the network and through a physical relay wired to its power switch or WOL packets. Built for managing a completely remote/isolated machine where physical access isn't an option.

## Features

Only one authorized Telegram user ID can issue commands:

- `/wol` — send a Wake-on-LAN magic packet
- `/hwtog` — toggle the PC's physical power switch via relay
- `/pwstat` — check the PC's power state (via a GPIO read of its power/LED line)
- `/ping` — check whether the PC responds on the network
- `/extip` — report the ESP's network's external (WAN) IP
- `/uptime` — report how long the bot has been running since boot
- `/ledon` / `/ledoff` — toggle the ESP's onboard LED
- `/ota` — enable OTA firmware updates for a 5-minute window
- `/alive` — bot liveness check
- `/start` — help text
- **ESP32 / ESP32-C3 only:** a named device registry, persisted in flash (NVS) — `/scan`, `/add`, `/devices`, `/remove`, `/select` (see the user manual below)

## Supported boards

- ESP8266
- ESP32
- ESP32-C3 (tested on an ESP32-C3 Super Mini)

Board detection and per-board differences (pin assignments, watchdog API, TLS root-cert setup, ICMP ping implementation) are handled automatically at compile time — no code changes needed when switching boards, only rewiring to match the pin table below.

## Setup

This is a [PlatformIO](https://platformio.org/) project. Libraries and board packages are declared in `platformio.ini` and downloaded automatically on the first build — nothing to install by hand.

1. Install PlatformIO (the VS Code extension, or PlatformIO Core for the `pio` command line).
2. Copy `src/secrets.h.example` to `src/secrets.h` and fill in your Wi-Fi credentials, Telegram bot token, your Telegram user ID, the target PC's MAC address, and its IP address.
3. Wire `ledPin`, `HWpin`, and `PWpin` per the pinout table below for whichever board you're flashing.
4. Build and flash the environment for your board — `esp32c3`, `esp32`, or `esp8266`:
   ```
   pio run -e esp32c3 -t upload
   ```
   If your exact dev board differs from the default for that environment, change its `board =` line in `platformio.ini`. Boards whose only serial port is the chip's native USB (such as the ESP32-C3 Super Mini) also need the commented-out `build_flags` there enabled for Serial output.
5. Watch the Serial monitor (`pio device monitor`, 115200 baud) to confirm Wi-Fi connects and the bot sends "Bot is alive!" to your Telegram user ID.

`src/secrets.h` is gitignored and must never be committed.

The ESP32 and ESP32-C3 builds use a larger app partition (`min_spiffs.csv`, 4 MB flash assumed). A board that was previously flashed with the default partition table must be flashed once over USB before OTA updates will work with this firmware.

### Project layout

| Path | Contents |
|---|---|
| `src/` | The firmware |
| `lib/core/` | Board-independent logic, shared by the firmware and the tests |
| `test/` | Unit tests that run on your PC: `pio test -e native` |
| `legacy/WoL/` | The original Arduino IDE sketch, kept for reference and no longer developed |
| `docs/` | Architecture, platform notes and build details |

## Pinout

| Role | ESP8266 | ESP32 | ESP32-C3 | Notes |
|---|---|---|---|---|
| `ledPin` | GPIO2 | GPIO2 | GPIO8 | Onboard status LED, active LOW |
| `HWpin` | GPIO5 | GPIO5 | GPIO4 | Pulsed to simulate a momentary press of the PC's physical power button (via relay/optocoupler) |
| `PWpin` | GPIO4 | GPIO18 | GPIO5 | Input reading the PC's power/LED status line. **Polarity is inverted**: `digitalRead(PWpin)` reads LOW when the PC is powered on |

ESP32-C3's GPIO2 is a boot-strapping pin, so its pinout can't simply mirror the ESP8266/ESP32 assignments — the table above already accounts for this. Physical wiring must match whichever board you flash.

## User manual

### Power control

- **`/wol`** — sends a Wake-on-LAN magic packet. On ESP8266, always targets the MAC address hardcoded in `secrets.h`. On ESP32/ESP32-C3, targets whichever device is currently selected in the device registry (see below) — replies "No device selected" if none is selected yet. WOL only ever needs a MAC address (it's a broadcast packet), so it's unaffected by the target device's IP changing.
- **`/hwtog`** — pulses the relay to simulate a physical power-button press on the PC, then reports its resulting power state. Always controls the one physical relay wired to the ESP, regardless of anything selected in the device registry.
- **`/pwstat`** — reports the PC's current power state via the GPIO read, without toggling anything.

### Diagnostics

- **`/ping`** — checks whether the target device responds on the network. ESP8266 always targets the IP hardcoded in `secrets.h`. ESP32/ESP32-C3 target whichever device is currently selected — if that device's IP has drifted (e.g. a new DHCP lease), re-run `/add` or `/scan` to refresh the stored IP; `/ping` always uses whatever IP is currently saved, it does not auto-detect drift.
- **`/extip`** — reports the external (WAN) IP address of the network the ESP is connected to.
- **`/uptime`** — reports time since boot, as `Xd Xh Xm Xs`.
- **`/alive`** — a simple liveness check; replies "yuuup!" if the bot is running.

### Device registry (ESP32 / ESP32-C3 only)

This replaces the old single hardcoded target device with a named registry of network devices, so you can track more than one machine and recover from DHCP IP drift without reflashing. Storage is in flash (NVS), so it survives reboots; capped at 10 saved devices.

- **`/scan [start] [end]`** — scans a range of addresses on the ESP's own subnet via ARP requests (fast, and finds devices that don't respond to ping). With no arguments, scans `.1`–`.50`; both values must be between 1 and 254. Replies with a list of discovered `IP / MAC` pairs. Nothing is saved automatically — scan results are shown once and then discarded.
- **`/add <name> <ip-or-mac>`** — saves a device under a name you choose. Give it either an IP (e.g. `/add livingroom-pc 192.168.1.42`) — the ESP sends one ARP request to resolve its MAC — or a MAC address (e.g. `/add livingroom-pc AA:BB:CC:DD:EE:FF`) — the ESP scans the whole subnet (`.1`–`.254`, up to about 10 seconds) to find which device currently has that MAC and recovers its IP. Device names can't contain `<`, `>`, or `&` characters (these have special meaning in the bot's message formatting).
- **`/devices`** — lists every saved device (name, IP, MAC), and marks which one is currently selected.
- **`/remove <name>`** — deletes a saved device.
- **`/select <name>`** — sets which saved device `/wol` and `/ping` act on.

**Recovering from IP drift:** since `/wol` only needs a MAC and `/ping` uses whatever IP was last saved, if a device's IP changes (new DHCP lease) just `/add` it again by the same name and its stored IP updates in place — or `/add` it again by MAC to have the ESP re-locate it on the network automatically.

### ESP controls

- **`/ledon`** / **`/ledoff`** — toggle the ESP's onboard LED.
- **`/ota`** — opens a 5-minute window during which the device accepts an OTA firmware update (`pio run -e <env> -t upload --upload-port <device-ip>`). Replies with the device's current IP. No password is required, so only trigger this on a network you trust during that window. You'll get a Telegram message when the update starts, and another when it completes or fails.

## Notes

- Board-independent logic has unit tests (`pio test -e native`). Everything that touches hardware or the network is verified manually on real boards.
- On boot, any Telegram messages sent while the bot was offline are discarded rather than executed, so a queued command from before a restart won't fire unexpectedly.
- WiFi reconnection is actively monitored (checked every 30 seconds) as defense-in-depth against known gaps in the platform's built-in auto-reconnect behavior.
