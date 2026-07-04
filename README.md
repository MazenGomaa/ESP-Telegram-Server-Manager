# ESP Remote Server Manager

A Telegram bot running on an ESP8266, ESP32, or ESP32-C3 that remotely controls a PC over the network and through a physical relay wired to its power switch. Built for managing a completely remote/isolated machine where physical access isn't an option.

## Features

Only one authorized Telegram user ID can issue commands:

- `/wol` — send a Wake-on-LAN magic packet
- `/hwtog` — toggle the PC's physical power switch via relay
- `/pwstat` — check the PC's power state (via a GPIO read of its power/LED line)
- `/ping` — check whether the PC responds on the network
- `/ledon` / `/ledoff` — toggle the ESP's onboard LED
- `/alive` — bot liveness check
- `/start` — help text

## Supported boards

- ESP8266
- ESP32
- ESP32-C3 (tested on an ESP32-C3 Super Mini)

Board detection and per-board differences (pin assignments, watchdog API, TLS root-cert setup, ICMP ping implementation) are handled automatically at compile time — no code changes needed when switching boards, only rewiring to match the pin table in `config.h`.

## Setup

1. Install the required libraries in your Arduino environment: `UniversalTelegramBot`, `WiFiUdp`/`WakeOnLan`, `ESPping` (used on ESP8266 only), plus the ESP8266 or ESP32 Arduino board package.
2. Copy `secrets.h.example` to `secrets.h` and fill in your Wi-Fi credentials, Telegram bot token, your Telegram user ID, the target PC's MAC address, and its IP address.
3. Wire `ledPin`, `HWpin`, and `PWpin` per the table in `config.h` for whichever board you're flashing.
4. Compile and flash `WoL.ino` with the Arduino IDE or `arduino-cli`, targeting your board's FQBN.
5. Watch the Serial monitor (115200 baud) to confirm Wi-Fi connects and the bot sends "Bot is alive!" to your Telegram user ID.

`secrets.h` is gitignored and must never be committed.

## Notes

- There's no automated test suite — this is a single Arduino sketch, verified manually on real hardware.
- On boot, any Telegram messages sent while the bot was offline are discarded rather than executed, so a queued command from before a restart won't fire unexpectedly.
