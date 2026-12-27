> **Note:** This is a vibe coded project and was built by Claude Code, working iteratively with the project owner across design, implementation, review, testing, and fixes, feel free to add your own tests and verification, open issues or reuse.

# ESP Telegram Server Manager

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
| Power channels: relay + sense-line pairs (five; four on ESP8266) | `/on`, `/off`, `/tog`, `/pwstat` | all |
| Naming a channel after a device | `/bind`, `/unbind` | all |
| Network | `/wol`, `/ping`, `/extip` | all |
| Device registry: named devices saved in flash | `/scan`, `/add`, `/devices`, `/remove`, `/select` | all |
| The ESP itself | `/uptime`, `/version`, `/alive`, `/restart`, `/ledon`, `/ledoff`, `/ota` | all |
| Help | `/start`, `/help` | all |

The ESP8266 has four power channels instead of five, and no pin latch through a restart. See [ESP8266](#esp8266).

## Supported boards

| Board | Status |
|---|---|
| ESP32 | Fully tested, on a breadboard with LEDs on the relay pins and jumpers on the sense pins. Not yet tested with real relays and machines. |
| ESP32-C3 (Super Mini) | Runs the same firmware. Boot, commands, scanning and the restart latch are checked on a bare breadboard; the relay and sense pins have not been exercised with LEDs or real hardware. |
| ESP8266 | Same commands, on a 4-relay module: four power channels with relay state saved across restarts, and the device registry and scanning. Tested by the owner on his board with a 4-relay module. |

Board differences (pins, watchdog, TLS setup, ping) are handled at compile time. You pick the build environment for your board and wire it to match.

## Setup

This is a [PlatformIO](https://platformio.org/) project. Libraries and board packages are declared in `platformio.ini` and downloaded on the first build.

1. Install PlatformIO: the VS Code extension, or PlatformIO Core for the `pio` command line.
2. Copy `src/secrets.h.example` to `src/secrets.h` and fill in:
   - your Wi-Fi name and password,
   - your Telegram bot token (from [@BotFather](https://t.me/BotFather)),
   - your own Telegram user ID, the only account the bot will obey.

   Machines are added later, from Telegram (see [First steps](#first-steps)).
3. Wire the board as described under [Wiring](#wiring).
4. Build and flash the environment for your board (`esp32`, `esp32c3` or `esp8266`):
   ```
   pio run -e esp32 -t upload
   ```
   If your dev board differs from the default for that environment, change its `board =` line in `platformio.ini`.
5. Open the serial monitor (`pio device monitor`, 115200 baud). You should see the Wi-Fi join, the signal strength, "Telegram connected" and "Setup done", and the bot sends you "Bot is alive!".
6. In Telegram, send `/start`.
7. Optional: give the bot a command menu. Send `/setcommands` to [@BotFather](https://t.me/BotFather), pick your bot, and paste:
   ```
   start - Everyday commands
   help - All commands, or one group: power, net, devices, esp
   pwstat - Power state of all channels, or one
   on - Turn on a channel or device
   off - Turn off; add -f to force a hung machine off
   tog - Press the power button or flip the supply relay
   wol - Wake the selected device (Wake-on-LAN)
   ping - Check whether the selected device is on the network
   scan - Scan the network; commands sent during it are ignored
   add - Save a device: name plus ip, mac or #row
   devices - List saved devices
   select - Choose the default device
   remove - Delete a saved device
   bind - Tie a saved device to a channel
   unbind - Untie a device from its channel
   extip - External IP of this network
   uptime - Time since boot
   version - Firmware, last restart reason, signal
   alive - Check the bot is running
   ledon - Onboard LED on
   ledoff - Onboard LED off
   ota - Allow a firmware update for 5 minutes
   restart - Restart the ESP
   ```
   The menu sends a command bare. Commands that take arguments (`/add pc #3`, `/bind pc 1`, `/off -f 2`) answer with their usage line; type those in full. The same list fits every board.

`src/secrets.h` is gitignored and must never be committed.

**Flash layout:** the ESP32 and ESP32-C3 builds use a larger app partition (`min_spiffs.csv`, 4 MB flash assumed). A board previously flashed with the default layout must be flashed once over USB before OTA updates will work.

**Signal strength matters.** Aim for better than about −70 dBm where the board will live; `/version` shows the current signal. On a weak link the bot loses its connection to Telegram more often, and each reconnect pauses it for a few seconds.

## Wiring

### ESP32 and ESP32-C3: five power channels

Both boards have five channels, each with a relay output and a sense input. Channel numbers are fixed and mean the same thing on both boards.

- **Supply channel (1–3):** the relay switches the machine's power supply. It stays on or off.
- **Button channel (4–5):** the relay is wired across the machine's power button. Commands press it.
- **Relays are active LOW:** the pin idles HIGH and goes LOW to energise the relay.
- **Sense lines read LOW when the machine is on.** A MOSFET driven by the machine's 5 V pulls the pin to ground; the internal pull-up holds it HIGH otherwise.

#### ESP32

| Channel | Wired as | Relay output | Sense input |
|---|---|---|---|
| 1 | supply | IO23 | IO33 |
| 2 | supply | IO22 | IO25 |
| 3 | supply | IO21 | IO26 |
| 4 | button | IO19 | IO27 |
| 5 | button | IO18 | IO14 |

Status LED: IO2, active LOW.

#### ESP32-C3 Super Mini

| Channel | Wired as | Relay output | Sense input |
|---|---|---|---|
| 1 | supply | GPIO4 | GPIO20 |
| 2 | supply | GPIO3 | GPIO10 |
| 3 | supply | GPIO1 | GPIO6 |
| 4 | button | GPIO0 | GPIO5 |
| 5 | button | GPIO2 | GPIO7 |

Status LED: GPIO8 (the onboard LED), active LOW.

The same map, pin by pin:

| Pin | Used for | Pin | Used for |
|---|---|---|---|
| GPIO0 | relay 4 | GPIO7 | sense 5 |
| GPIO1 | relay 3 | GPIO8 | status LED (onboard) |
| GPIO2 | relay 5 | GPIO9 | **leave unconnected** (BOOT button) |
| GPIO3 | relay 2 | GPIO10 | sense 2 |
| GPIO4 | relay 1 | GPIO20 | sense 1 |
| GPIO5 | sense 4 | GPIO21 | **leave unconnected** (boot log output) |
| GPIO6 | sense 3 | | |

Three of the Super Mini's pins have a role at boot, which is why the map looks the way it does:

- **GPIO9** is the BOOT button. If it is LOW when the chip resets, the chip waits to be flashed instead of running. Nothing is connected to it.
- **GPIO21** carries the chip's boot log at every reset, which would rattle a relay. Nothing is connected to it.
- **GPIO2** must not be LOW when the chip resets. It carries relay 5, which is safe because an active-low relay input idles HIGH, and relay 5 is a button relay that is only driven for the moment of a press. **Never connect anything that pulls GPIO2 to ground**, such as a test LED from the pin to GND; wire a test LED from 3.3 V to the pin instead. GPIO2 must never be used as a sense input.

Serial output on the Super Mini goes over its USB port, not over GPIO20/21.

#### Changing the map

All of this describes the hardware, so it is set in `src/config.h` and changed by editing that file and reflashing:

| Array in `config.h` | Meaning |
|---|---|
| `RELAY_PINS`, `SENSE_PINS` | GPIO per channel; `-1` if a channel has no relay or no sense line |
| `CHANNEL_WIRING` | `WIRING_SUPPLY` or `WIRING_BUTTON` per channel |
| `RELAY_ACTIVE`, `SENSE_ACTIVE` | `ACTIVE_LOW` or `ACTIVE_HIGH` per channel |
| `SUPPLY_NC` | `true` if a supply load is on the relay's normally-closed contact |

> **Do not flash this firmware onto a board still wired for the old single-channel layout** (ESP32: relay on GPIO5, sense on GPIO18). GPIO18 is now a relay output; driving it against a sense circuit that pulls the line low can damage the pin.

### ESP8266

Four power channels on a 4-relay module. They follow the same rules as the ESP32 channels above and are set in the same `config.h` arrays, in the `ESP8266` block.

| Channel | Wired as | Relay output | Sense input |
|---|---|---|---|
| 1 | supply | GPIO5 | none |
| 2 | supply | GPIO4 | none |
| 3 | supply | GPIO13 | none |
| 4 | supply | GPIO12 | none |

Status LED: GPIO2, active LOW. Relays are active LOW by default; `RELAY_ACTIVE` sets it per channel, and `CHANNEL_WIRING` makes a channel a supply or a button.

What is different on this board:

- **At most one sense line.** With four pins on relays, GPIO14 is the only one left that is free at boot and has a pull-up. Put it in `SENSE_PINS` for the channel that needs it. An active-high sense line needs its own pull-down resistor; the ESP8266 has none built in.
- **A button channel without a sense line** only answers `/tog` and `/off -f`. `/on` and `/off` are refused, because the bot can't tell which way a press would go.
- **Relays drop for about a second at every restart.** The ESP8266 can't latch a pin through a reset. A supply relay that was on comes back on from the saved state as soon as the ESP has started. This happens at `/restart`, after an OTA update, and at the restart the ESP does by itself every 10 hours. A supply that must never blink should go through the relay's normally-closed contact, with `SUPPLY_NC` set.
- **Saved devices live in a file** on the chip's flash (LittleFS) rather than in NVS. The first boot after flashing formats that area, so the list starts empty.

## User manual

Send commands to your bot in Telegram. `/start` shows the everyday ones; `/help` shows all of them, and `/help power`, `/help net`, `/help devices` or `/help esp` shows one group. An unknown command gets "Unknown command".

Everything in this section applies to all three boards. On the ESP8266, channels are `1` to `4`, and `/version` leaves out the pin readings.

### First steps

1. **See what's on the network:** `/scan`. After about 8 seconds you get a numbered list.
2. **Save a machine:** `/add nas #3` saves row 3 of that list under the name `nas`.
3. **Tie it to a channel:** `/bind nas 1` if it is wired to channel 1.
4. **Make it your default:** `/select nas`.
5. **Use it:** `/pwstat`, `/on`, `/off`, `/wol`, `/ping`.

You can skip the names entirely and use channel numbers: `/on 1`, `/pwstat 4`.

### Targets

Power commands act on a **target**:

- a channel number, `1` to `5` (`1` to `4` on ESP8266), or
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

**`/bind <name> <channel>`** ties a saved device to a channel. **`/unbind <name>`** removes the tie. A channel holds one device at most, and neither command moves a relay.

### Network commands

- **`/wol`** sends a Wake-on-LAN packet to the selected device. It needs only the MAC address, so it works when the machine is off.
- **`/ping`** checks whether the selected device answers. It sends five pings over about 5 seconds. It uses the saved IP address; if that has changed, add the device again.
- **`/extip`** reports the external (WAN) IP address of the network the ESP is on.

### Device registry

Up to 10 named devices, saved in flash so they survive restarts.

- **`/scan [start] [end]`** lists what answers on the ESP's own network. With no arguments it covers addresses `.1` to `.50` and takes about 8 seconds; `/scan 1 254` covers everything and takes about 40. The bot confirms it has started and sends the list when it finishes. **Commands you send while a scan runs are ignored**, not run late: send them again once the list has arrived. Only one scan runs at a time. Each row shows a number, the last part of the IP address and the MAC address, plus the name if you've already saved that device. Phones that are asleep can be missed; scan again.
- **`/add <name> <what>`** saves a device. `<what>` is one of:
  - `#3`: row 3 of the last scan. The list is forgotten at the next scan or restart.
  - an IP address, such as `192.168.1.42`. The device must be on, so the ESP can read its MAC.
  - a MAC address, such as `AA:BB:CC:DD:EE:FF`. Saved at once. If that MAC is in the last scan, its IP is saved too. If not, the device is saved with the MAC only, which is enough for `/wol`; to give `/ping` an address, `/scan` while the machine is on (`/scan 1 254` if it is above `.50`) and add it again.

  Adding a name that already exists updates it. Names can't contain `<`, `>` or `&`, and can't be only digits.
- **`/devices`** lists the saved devices with their channel, IP and MAC, and marks the selected one.
- **`/remove <name>`** deletes one. It does not move a relay.
- **`/select <name>`** sets the default target for `/wol`, `/ping`, `/on`, `/off` and `/tog`.

**If a machine's IP address changes**, `/add` it again under the same name, by scan row, IP or MAC. `/wol` is unaffected, since it only uses the MAC.

### The ESP itself

- **`/alive`** replies "yuuup!" if the bot is running.
- **`/uptime`** reports the time since the last boot.
- **`/version`** reports when the firmware was built and for which board, what the relay and sense pins read at the last boot (`E` = a relay pin stayed energised through the reset, `r` = released), why the ESP last restarted, and the current Wi-Fi signal.
- **`/restart`** restarts the ESP. Supply relays keep their state.
- **`/ledon`**, **`/ledoff`** switch the onboard LED.
- **`/ota`** opens a 5-minute window for a firmware update over Wi-Fi and replies with the ESP's IP address. Upload with:
  ```
  pio run -e esp32 -t upload --upload-port <that-ip>
  ```
  The bot messages you when the update starts and when it completes or fails. There is no password: the window can only be opened from your Telegram account, but anyone on the same network could upload during those 5 minutes.

## Behaviour you can rely on

- **Commands sent while the bot was offline are thrown away**, not run when it comes back. A stale `/off` can't fire after a restart.
- **A command that reaches the bot more than 60 seconds after you sent it is not run**, for example after an internet outage. The bot replies "Not run: ... was sent 7 min ago" instead; send it again if you still want it.
- **A button relay is never left pressed.** Every press ends released, and none is energised at boot.
- **Supply relays survive restarts.** The ESP restarts itself every 10 hours, and after a fault. Relay pins are latched through that, and through `/restart`, so a supply stays as it was. On ESP8266 the state is restored but the relay drops for about a second first; see [ESP8266](#esp8266).
- **A power cut to the ESP, or its reset button, does release the relays** until it has booted and restored them. A supply that must never lose power should go through the relay's normally-closed contact, with `SUPPLY_NC` set for that channel.
- **The watchdog restarts a stuck ESP** within 30 seconds (8 on ESP8266).
- **Wi-Fi is rechecked every 30 seconds** and rejoined if it has dropped.
- **Replies are quick while you're using it.** The bot checks Telegram every half second for 30 seconds after any command, and every 3 seconds when idle, so the first command after a pause can take up to 3 seconds.

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| No reply to a command you just changed or added | A literal `<`, `>` or `&` in the reply text. Telegram silently drops such messages. |
| Replies take 10 seconds or more | Weak Wi-Fi. `/version` shows the signal; so does the serial log. |
| The ESP restarts by itself | Send `/version` and read "Last restart". "watchdog" means the loop was stuck, usually on a bad link; "brownout" means the supply dipped; "power-on" means it lost power. |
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

## License

MIT, see [LICENSE](LICENSE). The bundled `lib/AsyncTelegram2/` keeps its own MIT license file.
