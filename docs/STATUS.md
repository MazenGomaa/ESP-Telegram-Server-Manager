# Status and open items

Updated 2026-10-11 as a handoff. Start here in a new session, then read `CLAUDE.md`. Update or delete items as they are closed.

**The test checklists are in [TESTS.md](TESTS.md).** That is the next thing to do.

## Where things stand

**Code.** The work is on `feature/platformio-multichannel`, pushed to GitHub. It is **ahead of `main`** by the ESP8266 channel work of 2026-10-11, which is untested on hardware; merge it into `main` once sections A and B of the tests pass. The tag `esp32-complete` (`f4a0703`) marks the last build the owner tested fully on the ESP32. Native tests: 62 passing. All three environments compile.

**What changed on 2026-10-11.** The ESP8266 moved from its own relay code to the shared power channels: four channels, `/on`, `/off`, `/off -f`, `/tog`, `/pwstat` by number, relay state saved in EEPROM and restored at boot, restart reason in `/version`. `/hwtog` is gone. To make that possible, `core::Channels` takes a channel count, `channels_hw.cpp` builds for all boards, and the channel commands in `commands.cpp` moved out of the ESP32-only block. ESP32 and C3 behaviour is meant to be unchanged but has not been re-run on a board. Record: section 6d of the plan.

**What is flashed.** No board carries the current build.

| Board | Port | Build on it | State |
|---|---|---|---|
| ESP32 | COM12 (CH9102 adapter) | `cc1668a` | Booted cleanly at -49 dBm. Not re-tested by the owner since that reflash. |
| ESP32-C3 Super Mini | COM13 (native USB) | `cc1668a` | Booted cleanly. Channel 2's supply relay is saved as ON from earlier testing. |
| ESP8266 with a 4-relay module | not noted | the owner's own 4-relay edit (`/hwtog1`..`4`), never committed | Worked for him. Relays on GPIO5, 4, 13, 12; he says the module is active LOW. |

All boards use the same bot token. **Power only one at a time**, or they compete for messages.

**Network.** The boards join `<your-wifi-ssid>` (in `src/secrets.h`, gitignored). The ESP32 gets `192.168.1.x`, the C3 `192.168.1.x`. The earlier network, `<your-wifi-ssid>`, was too weak where the boards sit (-80 dBm and worse). The ESP8266's fixed `/wol` and `/ping` target is also in `secrets.h`.

**Test rig so far.** A breadboard. On the ESP32: LEDs from the relay pins to ground (lit = relay idle, dark = energised) and jumpers from sense pins to ground (grounded = "machine on"). On the C3: nothing confirmed attached. The ESP8266 has a real 4-relay module. No sense circuits or machines have been connected to any board.

## Open items, most useful first

1. **Test the ESP8266 channel build** - [TESTS.md](TESTS.md) section A. Never flashed.
2. **Spot-check the ESP32** after the channel code was shared - section B.
3. **Exercise the C3's relay and sense pins** - section C. Never done. Do not connect an LED from GPIO2 to ground.
4. **Merge the feature branch into `main`** once A and B pass. The owner says when.
5. **Real hardware** - section D.
6. **Watch for restarts and slow polls** - section E. The C3 used to restart on the watchdog because a Telegram reconnect could block for 30 s + 120 s; the limits are now 5 s and 8 s under a 30 s watchdog. No slow reconnect has been seen since, so the fix is reasoned, not demonstrated.

### ESP8266: what it has and what it can't do

- Has: four channels by number, saved relay state, restart reason. Wiring, relay polarity and sense pins are per channel in the `ESP8266` block of `config.h` (default: all supply, all active LOW, no sense pins).
- Not brought over, by the owner's choice for now: the device registry (`/add`, `/devices`, `/select`, `/bind`) and `/scan`. Both are feasible; the registry needs a storage layer (no `Preferences` on this chip) and the scan needs `arp.cpp` ported to its lwIP, which can only be confirmed on the board.
- Hardware limits: no pin latch, so an energised relay drops at every reset until boot restores it, including the 10-hour self-restart; one spare sense-capable pin (GPIO14); no internal pull-downs.
- Not done there: the Telegram reconnect limits. Its watchdog is fixed at 8 seconds.

### Housekeeping

- An empty file named `claude --resume 082edcaa-4aac-41ca-8f5b-5c0fe282a9da` sits in the project root, untracked. It looks like a mistyped shell command. Safe to delete; left for the owner.
- `origin/feature/telegram-features` is an old branch already merged into `main`. Can be deleted.
- `feature/platformio-multichannel` is ahead of `main` until the ESP8266 work is tested and merged.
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
| Device registry and `/scan` on the ESP8266 | Deferred by the owner on 2026-10-11; see above. |
| A separate `CHANNEL_WIRING` for the C3 | Not needed now that the C3 has five complete channels. |

## How this work has been done

- **Plan or discuss first** for anything that changes behaviour; the owner decides, then it is built. The agreed record is `docs/superpowers/plans/2026-10-04-platformio-multichannel.md`.
- **The owner tests on the board; commits and pushes happen when he says so.**
- **Flashing is fine during a test session** once he has said a board is connected, but check what is wired to it before driving new pins.
- **Questions about the chip or the network are settled by measurement**: a temporary, clearly marked block in `setup()`, read back over serial, then removed. See `docs/build.md`. `tools/serial_log.py` reads a board's serial output and survives the C3's port disappearing on reset.
- **The bot can only be driven from his Telegram account.** Serial shows what the board did, never what Telegram showed him, so say which of the two a claim rests on.
