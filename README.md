# ESP Remote Server Manager

> **Note:** This project was built by [Claude](https://claude.com/claude-code) (Anthropic's Claude Code), working iteratively with the project owner across design, implementation, review, and fixes.

A Telegram bot running on an ESP32, ESP32-C3 or ESP8266 that remotely powers, wakes and checks machines. It switches relays wired to their power supplies or power buttons, reads sense lines that show whether each machine is powered, and sends Wake-on-LAN packets. It is built for machines you can't physically reach, and the ESP is meant to run unattended, 24/7.

Only one Telegram account, set at build time, can give it commands.

## Contents

- [What it does](#what-it-does)
- [Supported boards](#supported-boards)
- [Setup](#setup)
- [Wiring](#wiring)
- [User manual](#user-manual)
- [Behaviour you can rely on](#behaviour-you-can-rely-on)
- [Troubleshooting](#troubleshooting)
- [Project layout](#project-layout)

## What it does

| Area | Commands | Boards |
|---|---|---|
| Power channels: up to five relay + sense-line pairs | `/on`, `/off`, `/tog`, `/pwstat`, `/bind`, `/unbind` | ESP32, ESP32-C3 |
| Network | `/wol`, `/ping`, `/extip` | all |
| Device registry: named devices saved in flash | `/scan`, `/add`, `/devices`, `/remove`, `/select` | ESP32, ESP32-C3 |
| The ESP itself | `/uptime`, `/version`, `/alive`, `/restart`, `/ledon`, `/ledoff`, `/ota` | all |
| Help | `/start`, `/help` | all |

The ESP8266 build is reduced: one relay, one sense line, and a single fixed target for `/wol` and `/ping`. See [ESP8266](#esp8266).

## Supported boards

| Board | Status |
|---|---|
| ESP32 | Fully tested, on a breadboard with LEDs on the relay pins and jumpers on the sense pins. Not yet tested with real relays and machines. |
| ESP32-C3 (Super Mini) | Builds, boots and connects. The power channels are not yet tested on it. |
| ESP8266 | Builds. Not tested since the move to PlatformIO. |

Board differences (pins, watchdog, TLS setup, ping) are handled at compile time. You pick the build environment for your board and wire it to match.

## Setup

This is a [PlatformIO](https://platformio.org/) project. Libraries and board packages are declared in `platformio.ini` and downloaded on the first build.

1. Install PlatformIO: the VS Code extension, or PlatformIO Core for the `pio` command line.
2. Copy `src/secrets.h.example` to `src/secrets.h` and fill in:
   - your Wi-Fi name and password,
   - your Telegram bot token (from [@BotFather](https://t.me/BotFather)),
   - your own Telegram user ID, the only account the bot will obey,
   - on ESP8266 only, the target PC's MAC and IP address. ESP32 boards ignore these two; you add devices from Telegram.
3. Wire the board as described under [Wiring](#wiring).
4. Build and flash the environment for your board (`esp32`, `esp32c3` or `esp8266`):
   ```
   pio run -e esp32 -t upload
   ```
   If your dev board differs from the default for that environment, change its `board =` line in `platformio.ini`.
5. Open the serial monitor (`pio device monitor`, 115200 baud). You should see the Wi-Fi join, the signal strength, "Telegram connected" and "Setup done", and the bot sends you "Bot is alive!".
6. In Telegram, send `/start`.

`src/secrets.h` is gitignored and must never be committed.

**Flash layout:** the ESP32 and ESP32-C3 builds use a larger app partition (`min_spiffs.csv`, 4 MB flash assumed). A board previously flashed with the default layout must be flashed once over USB before OTA updates will work.

**Signal strength matters.** Aim for better than about −70 dBm where the board will live. On a weak link (−80 dBm and worse) replies took 10–15 seconds and the board occasionally restarted itself.

## Wiring

### ESP32 and ESP32-C3: five power channels

Channel numbers are fixed. A channel can have a relay, a sense line, or both. `—` means that board has no pin for it.

| Channel | Wired as | ESP32 relay | ESP32 sense | ESP32-C3 relay | ESP32-C3 sense |
|---|---|---|---|---|---|
| 1 | supply | IO23 | IO33 | GPIO4 | GPIO20 |
| 2 | supply | IO22 | IO25 | GPIO3 | GPIO10 |
| 3 | supply | IO21 | IO26 | GPIO1 | — |
| 4 | button | IO19 | IO27 | GPIO0 | — |
| 5 | button | IO18 | IO14 | — | GPIO7 |

- **Supply channel:** the relay switches the machine's power supply. It stays on or off.
- **Button channel:** the relay is wired across the machine's power button. Commands press it.
- **Relays are active LOW:** the pin idles HIGH and goes LOW to energise the relay.
- **Sense lines read LOW when the machine is on.** A MOSFET driven by the machine's 5 V pulls the pin to ground; the internal pull-up holds it HIGH otherwise.
- **Status LED:** GPIO2 on ESP32, GPIO8 on ESP32-C3, active LOW.
- **ESP32-C3:** GPIO8, GPIO9 and GPIO21 are deliberately not used for channels, because they affect boot or carry the boot log. As a result the C3 has no complete button channel.

All of this describes the hardware, so it is set in `src/config.h` and changed by editing that file and reflashing:

| Array in `config.h` | Meaning |
|---|---|
| `RELAY_PINS`, `SENSE_PINS` | GPIO per channel; `-1` if the channel has none |
| `CHANNEL_WIRING` | `WIRING_SUPPLY` or `WIRING_BUTTON` per channel |
| `RELAY_ACTIVE`, `SENSE_ACTIVE` | `ACTIVE_LOW` or `ACTIVE_HIGH` per channel |
| `SUPPLY_NC` | `true` if a supply load is on the relay's normally-closed contact |

> **Do not flash this firmware onto a board still wired for the old single-channel layout** (ESP32: relay on GPIO5, sense on GPIO18). GPIO18 is now a relay output; driving it against a sense circuit that pulls the line low can damage the pin.

### ESP8266

| Role | Pin | Notes |
|---|---|---|
| Status LED | GPIO2 | Active LOW |
| Relay (`HWpin`) | GPIO5 | Idles HIGH, pulsed LOW to press the power button |
| Sense (`PWpin`) | GPIO4 | Reads LOW when the PC is on |

## User manual

Send commands to your bot in Telegram. `/start` shows the everyday ones; `/help` shows all of them, and `/help power`, `/help net`, `/help devices` or `/help esp` shows one group. An unknown command gets "Unknown command".

Everything in this section applies to ESP32 and ESP32-C3. The ESP8266 commands are listed [at the end](#esp8266-commands).

### First steps

1. **See what's on the network:** `/scan`. After about 8 seconds you get a numbered list.
2. **Save a machine:** `/add nas #3` saves row 3 of that list under the name `nas`.
3. **Tie it to a channel:** `/bind nas 1` if it is wired to channel 1.
4. **Make it your default:** `/select nas`.
5. **Use it:** `/pwstat`, `/on`, `/off`, `/wol`, `/ping`.

You can skip the names entirely and use channel numbers: `/on 1`, `/pwstat 4`.

### Targets

Power commands act on a **target**:

- a channel number, `1` to `5`, or
- the name of a saved device that is bound to a channel.

If you leave the target out, `/on`, `/off` and `/tog` act on the device you chose with `/select`. If nothing is selected, or the selected device has no channel bound, nothing happens and the bot says why. Every reply names the channel it acted on.

### Power commands

What a command does depends on how the channel is wired.

| Command | Supply channel (1–3) | Button channel (4–5) |
|---|---|---|
| `/on [target]` | Switches the relay on and keeps it on. | Presses the power button, but only if the sense line shows the machine is off. |
| `/off [target]` | Switches the relay off and keeps it off. | Presses the power button, but only if the sense line shows the machine is on. This asks the operating system to shut down; it is not a guarantee. |
| `/off -f <target>` | Same as `/off`. | Hard power-off for a hung machine: holds the button for 5 seconds. Skipped if the machine already reads off. Always needs an explicit target. |
| `/tog [target]` | Flips the relay. | Presses the button, whatever the current state. |

- `/on` and `/off` are safe to repeat: if the machine is already in that state you get "Already on" or "Already off" and nothing moves.
- On a button channel with no sense line, `/on` and `/off` are refused because the bot can't tell which way a press would go. Use `/tog`.
- After any relay action, that channel refuses further actions for 5 seconds.

**`/pwstat`** shows every channel, two lines each:

```
1 nas (selected)
relay ON, sense ON

4
sense off
```

"relay" is the state of a supply relay. "sense" is what the machine itself reports. If a supply relay is ON but sense is off, the relay is closed and the machine still isn't powered. `/pwstat <target>` shows one channel with its wiring.

**`/bind <name> <1-5>`** ties a saved device to a channel. **`/unbind <name>`** removes the tie. A channel holds one device at most, and neither command moves a relay.

### Network commands

- **`/wol`** sends a Wake-on-LAN packet to the selected device. It needs only the MAC address, so it works when the machine is off.
- **`/ping`** checks whether the selected device answers. It sends five pings over about 5 seconds. It uses the saved IP address; if that has changed, add the device again.
- **`/extip`** reports the external (WAN) IP address of the network the ESP is on.

### Device registry

Up to 10 named devices, saved in flash so they survive restarts.

- **`/scan [start] [end]`** lists what answers on the ESP's own network. With no arguments it covers addresses `.1` to `.50` and takes about 8 seconds; `/scan 1 254` covers everything and takes about 40. It runs in the background: the bot confirms it has started, keeps answering other commands, and sends the list when it finishes. Only one scan runs at a time. Each row shows a number, the last part of the IP address and the MAC address, plus the name if you've already saved that device. Phones that are asleep can be missed; scan again.
- **`/add <name> <what>`** saves a device. `<what>` is one of:
  - `#3`: row 3 of the last scan. The list is forgotten at the next scan or restart.
  - an IP address, such as `192.168.1.42`. The device must be on, so the ESP can read its MAC.
  - a MAC address, such as `AA:BB:CC:DD:EE:FF`. The ESP searches the whole network in the background (up to about 40 seconds) and messages you when it's saved. If the machine is off it is saved with the MAC only, which is enough for `/wol`; add it again while it is on to give `/ping` an address.

  Adding a name that already exists updates it. Names can't contain `<`, `>` or `&`, and can't be only digits.
- **`/devices`** lists the saved devices with their channel, IP and MAC, and marks the selected one.
- **`/remove <name>`** deletes one. It does not move a relay.
- **`/select <name>`** sets the default target for `/wol`, `/ping`, `/on`, `/off` and `/tog`.

**If a machine's IP address changes**, `/add` it again under the same name, by scan row, IP or MAC. `/wol` is unaffected, since it only uses the MAC.

### The ESP itself

- **`/alive`** replies "yuuup!" if the bot is running.
- **`/uptime`** reports the time since the last boot.
- **`/version`** reports when the firmware was built and for which board, and what the relay and sense pins read at the last boot (`E` = a relay pin stayed energised through the reset, `r` = released).
- **`/restart`** restarts the ESP. Supply relays keep their state.
- **`/ledon`**, **`/ledoff`** switch the onboard LED.
- **`/ota`** opens a 5-minute window for a firmware update over Wi-Fi and replies with the ESP's IP address. Upload with:
  ```
  pio run -e esp32 -t upload --upload-port <that-ip>
  ```
  The bot messages you when the update starts and when it completes or fails. There is no password: the window can only be opened from your Telegram account, but anyone on the same network could upload during those 5 minutes.

### ESP8266 commands

`/wol`, `/ping`, `/extip`, `/uptime`, `/version`, `/alive`, `/restart`, `/ledon`, `/ledoff`, `/ota`, `/start` and `/help` work as above, with `/wol` and `/ping` always aimed at the MAC and IP in `secrets.h`. In place of the power channels it has:

- **`/hwtog`** pulses the single relay, then reports the power state.
- **`/pwstat`** reports the power state.

## Behaviour you can rely on

- **Commands sent while the bot was offline are thrown away**, not run when it comes back. A stale `/off` can't fire after a restart.
- **A button relay is never left pressed.** Every press ends released, and none is energised at boot.
- **Supply relays survive restarts.** The ESP restarts itself every 10 hours, and after a fault. Relay pins are latched through that, and through `/restart`, so a supply stays as it was.
- **A power cut to the ESP, or its reset button, does release the relays** until it has booted and restored them. A supply that must never lose power should go through the relay's normally-closed contact, with `SUPPLY_NC` set for that channel.
- **The watchdog restarts a stuck ESP** within 8 seconds.
- **Wi-Fi is rechecked every 30 seconds** and rejoined if it has dropped.

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| No reply to a command you just changed or added | A literal `<`, `>` or `&` in the reply text. Telegram silently drops such messages. |
| Replies take 10 seconds or more | Weak Wi-Fi. Check the "Signal" line in the serial log at boot. |
| `/scan` misses a device that `/ping` reaches | Run it again. On a network that drops fast broadcast traffic, raise `ARP_REQUEST_GAP_MS` in `config.h`. |
| `/ping` says "not connected" and the serial log shows `ping_sock: send error=0` | The target isn't on the network. The log line is noise. |
| Two boards answer erratically | They share one bot token. Run one at a time, or give each its own token. |
| OTA upload fails on a board flashed before this version | The partition layout changed. Flash once over USB. |
| No serial output from an ESP32-C3 | Its Serial goes over the chip's native USB port, not a UART adapter. |

## Project layout

| Path | Contents |
|---|---|
| `src/` | The firmware |
| `lib/core/` | Board-independent logic, shared by the firmware and the tests |
| `test/` | Unit tests that run on your PC: `pio test -e native` |
| `legacy/WoL/` | The original Arduino IDE sketch, kept for reference and no longer developed |
| `docs/` | Architecture, platform notes and build details |

Board-independent logic is unit-tested. Everything that touches hardware or the network is verified by hand on real boards.
