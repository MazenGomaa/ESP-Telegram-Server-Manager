# ESP Remote Server Manager

> **Note:** This project was built by [Claude](https://claude.com/claude-code) (Anthropic's Claude Code), working iteratively with the project owner across design, implementation, review, and fixes.

A Telegram bot running on an ESP8266, ESP32, or ESP32-C3 that remotely powers, wakes and checks machines: through relays wired to their power buttons or supplies, sense lines that read whether each machine is powered, and Wake-on-LAN packets. Built for managing remote/isolated machines where physical access isn't an option. The ESP is meant to run unattended, 24/7.

## Features

Only one authorized Telegram user ID can issue commands:

- **Power channels (ESP32 / ESP32-C3):** up to five relay + sense-line pairs — `/on`, `/off`, `/tog`, `/pwstat`, `/bind`, `/unbind`
- `/wol` — send a Wake-on-LAN magic packet
- `/ping` — check whether a machine responds on the network
- **Device registry (ESP32 / ESP32-C3):** named devices persisted in flash — `/scan`, `/add`, `/devices`, `/remove`, `/select`
- `/extip` — report the external (WAN) IP of the ESP's network
- `/uptime`, `/version`, `/alive`, `/restart` — diagnostics and control of the ESP itself
- `/ledon` / `/ledoff` — toggle the ESP's onboard LED
- `/ota` — enable OTA firmware updates for a 5-minute window
- `/start`, `/help` — a short greeting, and the full command list (`/help power`, `/help net`, `/help devices`, `/help esp` for one topic)

ESP8266 has a reduced feature set: one relay, one sense line, and a single hardcoded target for `/wol` and `/ping`.

## Supported boards

- ESP8266
- ESP32
- ESP32-C3 (tested on an ESP32-C3 Super Mini)

Board detection and per-board differences (pin assignments, watchdog API, TLS root-cert setup, ICMP ping implementation) are handled automatically at compile time — no code changes needed when switching boards, only rewiring to match the pin table below.

## Setup

This is a [PlatformIO](https://platformio.org/) project. Libraries and board packages are declared in `platformio.ini` and downloaded automatically on the first build — nothing to install by hand.

1. Install PlatformIO (the VS Code extension, or PlatformIO Core for the `pio` command line).
2. Copy `src/secrets.h.example` to `src/secrets.h` and fill in your Wi-Fi credentials, Telegram bot token, your Telegram user ID, the target PC's MAC address, and its IP address.
3. Wire the relays and sense lines per the pinout below for whichever board you're flashing.
4. Build and flash the environment for your board — `esp32c3`, `esp32`, or `esp8266`:
   ```
   pio run -e esp32c3 -t upload
   ```
   If your exact dev board differs from the default for that environment, change its `board =` line in `platformio.ini`. The `esp32c3` environment sends Serial over the chip's native USB.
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

### ESP32 and ESP32-C3: five power channels

Channel numbers are fixed. A channel can have a relay, a sense line, or both; `—` means that board has no pin for it.

| Channel | ESP32 relay | ESP32 sense | ESP32-C3 relay | ESP32-C3 sense |
|---|---|---|---|---|
| 1 | IO23 | IO33 | GPIO4 | GPIO20 |
| 2 | IO22 | IO25 | GPIO3 | GPIO10 |
| 3 | IO21 | IO26 | GPIO1 | — |
| 4 | IO19 | IO27 | GPIO0 | — |
| 5 | IO18 | IO14 | — | GPIO7 |

- **Status LED:** GPIO2 on ESP32, GPIO8 on ESP32-C3, active LOW.
- **Channels 1–3 are supply relays** (the relay switches the machine's supply). **Channels 4–5 are button relays** (the relay is across the machine's power button).
- **Relays** are active LOW: the pin idles HIGH and goes LOW to energise the relay.
- **Sense lines** read "LOW = powered on" with the internal pull-up enabled: a MOSFET driven by the machine's 5 V pulls the GPIO to ground.
- All of this describes the hardware, so it is set in `src/config.h` (`CHANNEL_WIRING`, `RELAY_ACTIVE`, `SENSE_ACTIVE`, `SUPPLY_NC`, and the pin arrays). For a different board revision, edit those arrays and reflash.
- On the ESP32-C3, GPIO8, GPIO9 and GPIO21 are deliberately not used for channels: they affect boot or carry the boot log.

**Do not flash this firmware onto a board still wired for the old single-channel layout** (ESP32: relay on GPIO5, sense on GPIO18). GPIO18 is now a relay *output*; driving it against a sense circuit that pulls the line low can damage the pin.

### ESP8266: one relay, one sense line

| Role | Pin | Notes |
|---|---|---|
| `ledPin` | GPIO2 | Onboard status LED, active LOW |
| `HWpin` | GPIO5 | Idles HIGH, pulsed LOW to press the power button |
| `PWpin` | GPIO4 | Reads LOW when the PC is powered on |

## User manual

### Power channels (ESP32 / ESP32-C3)

A **target** is a channel number (`1`–`5`) or the name of a saved device bound to a channel. If you leave the target out, `/on`, `/off` and `/tog` act on the device chosen with `/select`, the same as `/wol` and `/ping`; if nothing is selected, or that device has no channel bound, nothing happens and the bot says why. Every reply names the channel it acted on.

What a command does depends on how the channel is wired:

| Command | Button channel (4, 5) | Supply channel (1, 2, 3) |
|---|---|---|
| `/on [target]`, `/off [target]` | Checks the sense line and presses the power button only if the machine isn't already in that state. `/off` is a request to the operating system, not a guarantee. | Sets the relay and keeps it. The state is saved and restored at boot. |
| `/off -f <target>` | Hard power-off: holds the button for 5 seconds, for a hung machine. Skipped if the sense line already reads off. Always needs an explicit target. | Same as `/off`. |
| `/tog [target]` | Presses the button, whatever the current state. | Flips the relay. |

- **`/pwstat [target]`** — with no target, one line per channel: the bound device, the supply relay state, and what the sense line reads. With a target, that one channel in full.
- **`/bind <name> <1-5>`**, **`/unbind <name>`** — attach or detach a saved device's name to a channel. A channel holds one device at most.

Safety behaviour:

- **5-second cooldown per channel** between relay actions, so a repeated message can't switch a machine on and straight back off.
- **Removing or unbinding a device never moves a relay.** State belongs to the channel.
- **A button relay is never energised at boot.**
- **Resets:** the ESP restarts itself every 10 hours and after any fault. Relay pins are latched through such a restart, so supply relays stay as they were. A power cycle of the ESP, or its reset button, does release them for a moment; a supply that must never lose power should be wired through the relay's normally-closed contact, with `SUPPLY_NC` set for that channel in `config.h`.

### Network

- **`/wol`** — sends a Wake-on-LAN magic packet to the selected device (ESP8266: the MAC in `secrets.h`). WOL only needs a MAC, so it is unaffected by the device's IP changing.
- **`/ping`** — checks whether the selected device responds (ESP8266: the IP in `secrets.h`). It uses the saved IP; if that has drifted, `/add` the device again.

### Power control on ESP8266

- **`/hwtog`** — pulses the single relay, then reports the power state.
- **`/pwstat`** — reports the power state.

### Diagnostics

- **`/extip`** — reports the external (WAN) IP address of the network the ESP is connected to.
- **`/uptime`** — reports time since boot, as `Xd Xh Xm Xs`.
- **`/version`** — reports when the running firmware was built and for which board, and what the relay and sense pins read at the last boot.
- **`/restart`** — restarts the ESP.
- **`/alive`** — a simple liveness check; replies "yuuup!" if the bot is running.

### Device registry (ESP32 / ESP32-C3 only)

This replaces the old single hardcoded target device with a named registry of network devices, so you can track more than one machine and recover from DHCP IP drift without reflashing. Storage is in flash (NVS), so it survives reboots; capped at 10 saved devices.

- **`/scan [start] [end]`** — scans a range of addresses on the ESP's own subnet via ARP requests (fast, and finds devices that don't respond to ping). With no arguments, scans `.1`–`.50`, which takes about 8 seconds; both values must be between 1 and 254, and the full range takes about 40 seconds, during which the bot answers nothing else. Replies with a numbered list of last octet and MAC; a row that matches a saved device also shows its name. Nothing is saved automatically. The list is kept until the next scan or restart so rows can be saved by number.
- **`/add <name> <ip, mac or #row>`** — saves a device under a name you choose. Give it a row of the last scan (e.g. `/add livingroom-pc #3`), or an IP (e.g. `/add livingroom-pc 192.168.1.42`) — the ESP sends one ARP request to resolve its MAC —, or a MAC address (e.g. `/add livingroom-pc AA:BB:CC:DD:EE:FF`) — the ESP scans the whole subnet (`.1`–`.254`, up to about 40 seconds, stopping as soon as it is found) to find which device currently has that MAC and recovers its IP. If the machine is off and can't be found, a new device is still saved with its MAC only, so `/wol` works; add it again while it is on to give `/ping` an IP. Device names can't contain `<`, `>`, or `&`, and can't be only digits (a bare number always means a channel).
- **`/devices`** — a numbered list of every saved device (name, bound channel, IP, MAC), marking the selected one.
- **`/remove <name>`** — deletes a saved device.
- **`/select <name>`** — sets which saved device `/wol`, `/ping`, and target-less `/on`, `/off` and `/tog` act on.

**Recovering from IP drift:** since `/wol` only needs a MAC and `/ping` uses whatever IP was last saved, if a device's IP changes (new DHCP lease) just `/add` it again by the same name and its stored IP updates in place — or `/add` it again by MAC to have the ESP re-locate it on the network automatically.

### ESP controls

- **`/ledon`** / **`/ledoff`** — toggle the ESP's onboard LED.
- **`/ota`** — opens a 5-minute window during which the device accepts an OTA firmware update (`pio run -e <env> -t upload --upload-port <device-ip>`). Replies with the device's current IP. No password is required, so only trigger this on a network you trust during that window. You'll get a Telegram message when the update starts, and another when it completes or fails.

## Notes

- Board-independent logic has unit tests (`pio test -e native`). Everything that touches hardware or the network is verified manually on real boards.
- On boot, any Telegram messages sent while the bot was offline are discarded rather than executed, so a queued command from before a restart won't fire unexpectedly.
- WiFi reconnection is actively monitored (checked every 30 seconds) as defense-in-depth against known gaps in the platform's built-in auto-reconnect behavior.
