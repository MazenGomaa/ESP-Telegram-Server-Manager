# Boards: what is flashed, test rig, limits

What each board carries and what it has or has not been tested with. Update the table whenever a board is flashed. Current focus and next steps: [state.md](../state.md).

## What is flashed

Only the ESP8266 carries a recent build, and none carries the review fixes committed on 2026-12-04.

| Board | USB adapter | Build on it | State |
|---|---|---|---|
| ESP32 | CH9102 | `23e90d3` | Booted cleanly at -49 dBm. Not re-tested by the owner since that reflash. |
| ESP32-C3 Super Mini | native USB | `23e90d3` | Booted cleanly. Channel 2's supply relay is saved as ON from earlier testing. |
| ESP8266 (ESP8266EX) with a 4-relay module | CP2102 | `ad4ac84` (scan fix, `/add` by MAC), flashed 2026-10-20 | Boots at -22 dBm. Sections A and F of [TESTS.md](TESTS.md) passed. Free heap after boot 22.5 KB. |

Serial port numbers vary per machine: `pio device list`.

All boards use the same bot token. **Power only one at a time**, or they compete for messages.

**Network.** The boards join the Wi-Fi set in `src/secrets.h` (gitignored). An earlier network was too weak where the boards sit (-80 dBm and worse). `MAC_ADDR` and `PC_IP` are no longer used and can be deleted from an old `secrets.h`.

`esp32-complete` (`bcab156`) is the last build tested fully on the ESP32 and the fallback build.

## Test rig so far

A breadboard. On the ESP32: LEDs from the relay pins to ground (lit = relay idle, dark = energised) and jumpers from sense pins to ground (grounded = "machine on"). On the C3: nothing confirmed attached. The ESP8266 has a real 4-relay module. No sense circuits or machines have been connected to any board.

## What the ESP32 has not run yet

It still carries `23e90d3`. Since then, shared code changed in three ways:

- Restructured to serve the ESP8266 but meant to behave the same (`24dfc91`, `15e614b`: channel count as a parameter, one `commands.cpp`).
- New behaviour on all boards (`ad4ac84`: no polling and ignored commands during a scan, `/add` by MAC without a sweep, new serial log lines; then the 2026-12-04 review fixes).
- `23e90d3` itself (Telegram reconnect limits, fast polling), flashed but never re-tested by the owner.

ESP8266-only changes (LittleFS registry, EEPROM relay state, smaller TLS buffers, the ESP8266 branch of `arp.cpp`) don't reach the ESP32. The owner chose on 2026-10-20 to keep the new behaviour shared rather than ESP8266-only. Section B of [TESTS.md](TESTS.md) checks it.

## ESP8266: what it has and what it can't do

- Has: the full command set, with four channels, saved relay state (EEPROM), the device registry (LittleFS), `/scan`, restart reason. Wiring, relay polarity and sense pins are per channel in the `ESP8266` block of `config.h` (default: all supply, all active LOW, no sense pins).
- Hardware limits: no pin latch, so an energised relay drops at every reset until boot restores it, including the 10-hour self-restart; one spare sense-capable pin (GPIO14); no internal pull-downs.
- Not done there: the Telegram reconnect limits. Its watchdog is fixed at 8 seconds.

## ESP32-C3

Relay and sense pins never exercised (section C of [TESTS.md](TESTS.md)). Do not connect an LED from GPIO2 to ground.

## Restarts and slow polls

The C3 used to restart on the watchdog because a Telegram reconnect could block for 30 s + 120 s; the limits are now 5 s and 8 s under a 30 s watchdog. No slow reconnect has been seen since, so the fix is reasoned, not demonstrated (section E of [TESTS.md](TESTS.md)).
