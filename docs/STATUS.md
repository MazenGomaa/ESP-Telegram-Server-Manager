# Status and open items

Written 2026-10-06 as a handoff. Start here in a new session, then read `CLAUDE.md`. Update or delete items as they are closed; when the list is empty, delete this file.

## Where things stand

**Code.** `main` is at `cc1668a` and pushed to GitHub; that is the firmware on both boards. `feature/platformio-multichannel` is one commit ahead of it, locally only: the commit that adds this file and `tools/serial_log.py`, with no firmware change. The tag `esp32-complete` (`f4a0703`) marks the last build the owner tested fully on the ESP32. Native tests: 61 passing. All three environments compile.

**What is flashed.**

| Board | Port | Build | State |
|---|---|---|---|
| ESP32 | COM12 (CH9102 adapter) | `cc1668a` | Booted cleanly at −49 dBm. Not re-tested by the owner since the reflash. |
| ESP32-C3 Super Mini | COM13 (native USB) | `cc1668a` | Booted cleanly. Channel 2's supply relay is saved as ON from earlier testing. |
| ESP8266 | not connected | none of this | Compile-checked only. |

Both boards use the same bot token. **Power only one at a time**, or they compete for messages.

**Network.** The boards join `<your-wifi-ssid>` (in `src/secrets.h`, gitignored). The ESP32 gets `192.168.1.x`, the C3 `192.168.1.x`. The earlier network, `<your-wifi-ssid>`, was too weak where the boards sit (−80 dBm and worse).

**Test rig so far.** A breadboard. On the ESP32: LEDs from the relay pins to ground (lit = relay idle, dark = energised) and jumpers from sense pins to ground (grounded = "machine on"). On the C3: nothing confirmed attached. No real relays, sense circuits or machines have been connected to either board.

## Open items, most useful first

### 1. Exercise the C3's relay and sense pins

Never done. The firmware side was checked over serial (boot, commands, scan, pad hold), but nobody has watched a pin.

Pins: relays GPIO4, 3, 1, 0, 2 for channels 1–5; sense GPIO20, 10, 6, 5, 7. **Do not connect an LED from GPIO2 to ground**: GPIO2 must not be LOW at reset. A test LED for relay 5 goes from 3.3 V to the pin.

- `/pwstat`: all five channels show a sense reading; 1–3 also show a relay state.
- `/on 3`, `/off 3`: channel 3's relay pin (GPIO1) moves and stays.
- Ground GPIO5, then `/pwstat 4`, `/on 4` ("Already on"), `/off 4` (half-second press), `/off -f 4` (5-second hold).
- Ground GPIO7, then the same for channel 5, watching GPIO2.
- `/on 1`, `/restart`, `/version`: `1=E`, and "Last restart: software restart".
- Reset the board with a real relay module or LED on GPIO2 (to 3.3 V) and confirm it still boots.

### 2. Re-test the ESP32 on the current build

The owner's full LED checklist was run on `esp32-complete`. Since then the build gained the Telegram reconnect limits, the 30 s watchdog, faster polling and the restart reason in `/version`. These were tried on the C3 only.

- `/version`: shows "Last restart" and the signal.
- A fast run of eight `/ledon` / `/ledoff`: replies keep up.
- A spot check of `/on 1`, `/restart`, `/pwstat`, `/scan`.

### 3. Real hardware

Everything so far is LEDs and jumpers. With actual relay modules, the MOSFET sense circuits and a machine:

- `/off -f` really forces a hung machine off, and the 5 s hold is the right length for it.
- A supply relay stays closed through `/restart` with a real load.
- Sense polarity and the internal pull-ups suit the real circuit (`SENSE_ACTIVE` in `config.h`).
- Relay polarity suits the real modules (`RELAY_ACTIVE`).
- `SUPPLY_NC` has only ever been unit-tested.
- Whether the relay modules' input circuits hold the C3's GPIO2 HIGH at reset.

### 4. Watch for restarts and slow polls

The C3 was restarting on the watchdog because a Telegram reconnect inside the library could block for up to 30 s + 120 s. The limits are now 5 s and 8 s and the watchdog 30 s. **No slow reconnect has been observed since**, so the fix is reasoned, not demonstrated under stress.

- If a board restarts, `/version` gives the reason. "watchdog" would mean something still blocks for 30 s.
- The serial log prints `[slow] Telegram poll blocked for ...ms` for any poll over 2 s.
- The 10-hour self-restart has never actually been waited for on these builds.

### 5. ESP8266

Not flashed or run since the move to PlatformIO. It compiles. Unknowns: whether it boots, whether the `ESPping` library works under PlatformIO, and how the Telegram library's own handling of the ESP8266 watchdog interacts with ours. It keeps the old single relay, `/hwtog` and `/pwstat`.

### 6. Housekeeping

- An empty file named `claude --resume 082edcaa-4aac-41ca-8f5b-5c0fe282a9da` sits in the project root, untracked. It looks like a mistyped shell command. Safe to delete; left for the owner.
- `origin/feature/telegram-features` is an old branch already merged into `main`. Can be deleted.
- `feature/platformio-multichannel` is fully merged into `main`. Keep working on it, or delete it and branch again.
- The checkboxes in the older plan files under `docs/superpowers/plans/` were never ticked. They are historical.
- `legacy/WoL/` is frozen and still has the weaknesses fixed in the new firmware (boot under an 8 s watchdog, blocking burst scan, plain-HTTP `/extip`).

## Decided against, or deferred

Do not start these without the owner asking.

| Item | Status |
|---|---|
| Run-time channel settings (`/chset`, pulse/latch mode) | Built, then removed. Wiring is compile-time in `config.h`. |
| OTA password | Dropped by the owner: the window can only be opened from his Telegram account. |
| Tables in code blocks | Dropped: his Telegram client has no fixed-width font. Lists are plain lines. |
| Hostnames in `/scan` | Deferred. Probed on his LAN: 0 of 11 hosts answered NetBIOS, 1 answered mDNS, the router has no reverse DNS. |
| Power-change notifications (message when a sense line changes) | Deferred. |
| Health-based restart instead of the fixed 10 hours | Deferred. Less pressing now that relay pins are latched through restarts. |
| Inline keyboard buttons | Deferred. |
| A separate `CHANNEL_WIRING` for the C3 | Not needed now that the C3 has five complete channels. |

## How this work has been done

- **Plan or discuss first** for anything that changes behaviour; the owner decides, then it is built. The agreed record is `docs/superpowers/plans/2026-10-04-platformio-multichannel.md`.
- **The owner tests on the board; commits and pushes happen when he says so.**
- **Flashing is fine during a test session** once he has said a board is connected, but check what is wired to it before driving new pins.
- **Questions about the chip or the network are settled by measurement**: a temporary, clearly marked block in `setup()`, read back over serial, then removed. See `docs/build.md`. `tools/serial_log.py` reads a board's serial output and survives the C3's port disappearing on reset.
- **The bot can only be driven from his Telegram account.** Serial shows what the board did, never what Telegram showed him, so say which of the two a claim rests on.
