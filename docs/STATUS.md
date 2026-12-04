# Status and open items

Updated 2026-12-04 as a handoff. Start here in a new session, then read `CLAUDE.md`. Update or delete items as they are closed.

**The test checklists are in [TESTS.md](TESTS.md).** That is the next thing to do.

**2026-12-04: history rewritten, commit IDs changed.** The live bot token was in `docs/superpowers/plans/2026-07-04-esp32-port.md` on every branch and in history. It was replaced with `REDACTED_BOT_TOKEN` in all history (`git filter-repo` on a mirror clone), and the owner's Gmail address on commits was replaced with his GitHub noreply address (GitHub's email-privacy block refused the push otherwise). Force-pushed: all three branches and the `esp32-complete` tag. **Every commit ID changed;** the IDs in these docs are the new ones (old to new: `f4a0703` → `1a0911c`, `cc1668a` → `17edd58`, `556991a` → `95f96c1`, `ad38fac` → `b3d68b7`, `5d3f124` → `c3c129c`, `38e281d` → `0ec5dab`). The boards still carry the same code, only the IDs changed. Any other clone of the repo must be re-cloned, not pulled. This repo's local git identity is now the noreply address.
Still open: **revoke the token in @BotFather** (`/revoke`), put the new one in `src/secrets.h` and reflash every board; until then the rewrite only hides the token, it does not invalidate copies already made. The backup folder `..\ESP-Remote-Server-Manager.backup-2026-12-04` (made before the rewrite) still contains the old history with the token; delete it once this state is confirmed.
The project folder also moved on 2026-12-04, from `Desktop\ESP-Remote-Server-Manager` to `Desktop\Projects\ESP-Remote-Server-Manager`. The `.vscode` paths were updated and `.pio` was rebuilt clean; tests and all three builds pass there.

**Review fixes (2026-10-20, committed 2026-12-04, not flashed anywhere yet).** Native tests: 77 passing; all three environments compile (ESP8266 RAM 46.8%, flash 51.0%).

- AsyncTelegram2 vendored in `lib/AsyncTelegram2/` with a fix to a reply-reading loop that could spin for ever (platform-notes.md).
- Messages older than 60 s are not run; the owner gets "Not run: ... was sent N min ago" (`core/msgage`, owner's choice of limit and reply). The boot drain stops after 30 s in all. `/restart` confirms its own message before restarting.
- `/ping` on ESP32/C3 no longer crashes if a ping session can't start. The boot pin snapshot sets the relay level before enabling the output.
- Cleanup: dead `deviceExists()`, `Channels::config()`, `PacedSweep::stop()` (and its test) removed; `globals.h` and `uptime.*` folded into `send_wol.cpp` and `commands.cpp`; stale comments and doc paths fixed.
- **Still open from the review: [review-2026-10-20.md](review-2026-10-20.md).** Two owner decisions (LED polarity, `/scan` with one argument), possible faults to measure first, and clean-up refactors. The LED question was put to the owner and not yet answered; the clean-up (step C of the review) starts with it.
- Tests: TESTS.md section G.

**Next, in order:**

1. Owner: revoke the bot token in @BotFather, then put the new one in `src/secrets.h` (see above).
2. Flash the review fixes on the ESP8266 and run section G, together with F13 (the new `/add <name> <mac>`, committed as `c3c129c`).
3. Section B on the ESP32 (COM12), including B12 and B13, when the owner connects it.
4. Merge into `main` once B passes.
5. The open review items, starting with the owner's two decisions.

**What the ESP32 has not run yet.** It still carries `17edd58`. Since then, shared code changed in three ways: restructured to serve the ESP8266 but meant to behave the same (`95f96c1`, `b3d68b7`: channel count as a parameter, one `commands.cpp`); new behaviour on all boards (`c3c129c`: no polling and ignored commands during a scan, `/add` by MAC without a sweep, new serial log lines); and `17edd58` itself (Telegram reconnect limits, fast polling), flashed but never re-tested by the owner. ESP8266-only changes (LittleFS registry, EEPROM relay state, smaller TLS buffers, the ESP8266 branch of `arp.cpp`) don't reach the ESP32. The owner chose on 2026-10-20 to keep the new behaviour shared rather than ESP8266-only. `esp32-complete` (`1a0911c`) is the fallback build.

## Where things stand

**Code.** The work is on `feature/platformio-multichannel`, pushed to GitHub. It is **ahead of `main`** by the ESP8266 channel work of 2026-10-11 (tested on the ESP8266 on 2026-10-15). The ESP8266 device-registry stage is committed (`b3d68b7`). The work of 2026-10-20 (below: scan fix, `/add` by MAC, BotFather list) is committed as `c3c129c` and flashed on the ESP8266. Merge into `main` once section B of the tests (ESP32 spot check) passes. The tag `esp32-complete` (`1a0911c`) marks the last build the owner tested fully on the ESP32. Native tests: 73 passing. All three environments compile.

**What changed on 2026-10-11.** The ESP8266 moved from its own relay code to the shared power channels: four channels, `/on`, `/off`, `/off -f`, `/tog`, `/pwstat` by number, relay state saved in EEPROM and restored at boot, restart reason in `/version`. `/hwtog` is gone. To make that possible, `core::Channels` takes a channel count, `channels_hw.cpp` builds for all boards, and the channel commands in `commands.cpp` moved out of the ESP32-only block. ESP32 and C3 behaviour is meant to be unchanged but has not been re-run on a board. Record: section 6d of the plan.

**What is flashed.** Only the ESP8266 carries the current build.

| Board | Port | Build on it | State |
|---|---|---|---|
| ESP32 | COM12 (CH9102 adapter) | `17edd58` | Booted cleanly at -49 dBm. Not re-tested by the owner since that reflash. |
| ESP32-C3 Super Mini | COM13 (native USB) | `17edd58` | Booted cleanly. Channel 2's supply relay is saved as ON from earlier testing. |
| ESP8266 with a 4-relay module (ESP8266EX, MAC AA:BB:CC:DD:EE:FF) | COM5 (CP2102 adapter) | `c3c129c` (scan fix, `/add` by MAC), flashed 2026-10-20 | Boots at -22 dBm, IP 192.168.1.x. Sections A and F of TESTS.md passed. Free heap after boot 22.5 KB. |

All boards use the same bot token. **Power only one at a time**, or they compete for messages.

**Network.** The boards join `<your-wifi-ssid>` (in `src/secrets.h`, gitignored). The ESP32 gets `192.168.1.x`, the C3 `192.168.1.x`. The earlier network, `<your-wifi-ssid>`, was too weak where the boards sit (-80 dBm and worse). `MAC_ADDR` and `PC_IP` are no longer used and can be deleted from the owner's `secrets.h`.

**Test rig so far.** A breadboard. On the ESP32: LEDs from the relay pins to ground (lit = relay idle, dark = energised) and jumpers from sense pins to ground (grounded = "machine on"). On the C3: nothing confirmed attached. The ESP8266 has a real 4-relay module. No sense circuits or machines have been connected to any board.

## Work of 2026-10-20 (committed as `c3c129c`)

Everything in this section is committed and flashed on the ESP8266. Native tests: 73 passing; all three environments compile (ESP8266 RAM 46.7%, flash 50.9%).

The README's setup steps now include a command list to paste into @BotFather's `/setcommands`, so Telegram shows a command menu. Adding a command now also means adding it there (architecture.md).

### Fix: scan lists lost on the ESP8266

After `b3d68b7`, the owner found that `/scan` lists often never arrived. Two causes, both measured over serial (details and the dead ends in `platform-notes.md`):

- **Too little heap.** The TLS client's 16 KB receive buffer left 6 to 8 KB free, and sends stalled and failed below about 5.6 KB. `setBufferSizes(2048, 1024)` on ESP8266 (Telegram accepts the max fragment length extension); free heap after boot is now 22.5 KB.
- **Sending while a poll reply sat unread** fails on the ESP8266. Telegram is no longer polled while a scan runs (all boards; `updatePollPause()` in `main.cpp`, `core/pollpause` with a native test), and commands sent during a scan are discarded, as the owner chose.

Tested by the owner: six scans in a row, all lists arrived (TESTS.md F11); commands sent during a scan are ignored (F12).

### Change: `/add` by MAC without a sweep

At the owner's request, `/add <name> <mac>` no longer runs a 40-second sweep. It saves at once, taking the IP from the last scan's list if the MAC is in it, MAC only otherwise; re-adding replaces the entry, as the other `/add` forms do. The scan job's stop-at-MAC mode is gone. Flashed on the ESP8266; F13 still to run. Not yet run on the ESP32/C3, which share the pause and the new `/add`: the owner chose to keep both on all boards (2026-10-20), checked by B12 and B13 in section B. Serial now logs the command name in `[msg]` lines, `[scan]` lines for pause/finish/resume, and free heap at "Setup done".

## Last stage: device registry and /scan on the ESP8266 (done, committed as `b3d68b7`)

Started 2026-10-15, finished 2026-10-20: flashed over USB, section F of `TESTS.md` passed from Telegram, docs updated. Record: section 6d of the plan, extended.

**Agreed with the owner.** Bring the ESP32's device registry to the ESP8266: `/add`, `/devices`, `/remove`, `/select`, `/bind <name> <1-4>`, `/unbind`, `/wol` and `/ping` on the selected device, device names in `/pwstat`, `/help` topics. Also `/scan` and `/add` by IP, MAC or scan row. Retire `MAC_ADDR` and `PC_IP` from `secrets.h` (the owner will `/add` and `/select` his PC once). Same limit of 10 devices. **The owner asked for native tests and a check on the ESP itself (over serial) before he tests from Telegram.**

**What was done:**

- `lib/core/src/core/kvtext.*`: key/value table as escaped `key=value` lines. Test `test/test_kvtext`: 6 cases, passing.
- `src/file_prefs.*` (ESP8266 only): `FilePrefs`, the subset of `Preferences` that `devices.cpp` uses (`begin`, `end`, `getInt`, `putInt`, `getString`, `putString`, `remove`), typedef'd to `Preferences`. One LittleFS file per namespace, `/<ns>.kv`, loaded at `begin()`, written once at `end()` if changed: to `.tmp`, then renamed over. A leftover `.tmp` is ignored. The board's layout is `eagle.flash.4m1m.ld`, so there is a 1 MB file area; LittleFS formats it on first mount.
- `src/devices.cpp`: guard removed; includes `file_prefs.h` on ESP8266, `<Preferences.h>` on ESP32. No other change.
- `src/arp.cpp`: guard removed. On ESP8266 it finds the station `netif` by matching `WiFi.localIP()` in `netif_list` (falls back to `netif_default`), and the lock macros are empty (lwIP runs on the loop thread there).
- `src/scan.cpp` / `scan.h`: guard removed; includes `ESP8266WiFi.h` on ESP8266.
- `src/main.cpp`: `arp.h` and `scan.h` included for all boards; `setupArp()` (with a serial warning if it fails) and `handleScan()` run on all boards.
- The temporary experiment in `src/main.cpp` ran on 2026-10-20 and has been removed. Results: saving a device 241 ms, selecting 91 ms, removing 35 ms; the device survived a reset; ARP resolved the gateway in 11 ms; a scan of .1-.30 found 9 hosts, then 7 on the next boot (two phones, probably asleep), in about 5 seconds.
- `src/commands.cpp`: one command set for all boards. Board-specific only: `BOARD_NAME`, `resetReasonText()`, the pin snapshot in `/version`. Channel ranges come from `CHANNEL_COUNT`.
- `src/secrets.h.example`: `MAC_ADDR` and `PC_IP` removed; the owner can delete them from his `secrets.h`.
- Native tests: 68 passing. All three environments compile. ESP8266 RAM 46.5% (was 42.4%), flash 50.9% (was 46.0%).
- Docs: README, `CLAUDE.md`, `architecture.md`, `platform-notes.md` (ESP8266 ARP and LittleFS), plan section 6d, `TESTS.md` section F.

The "Unable to connect to Telegram server" line at every ESP8266 boot is explained: the clock is not set yet on the first attempt (platform-notes.md).

Section B of `TESTS.md` (ESP32 spot check) is still open and now also covers this stage's shared changes (the ESP32 and C3 run the same `commands.cpp`); run it before merging into `main`.

## Open items, most useful first

1. **ESP8266: nearly done.** Section A (channels) passed on 2026-10-15, section F (device registry, scan, the scan fix) on 2026-10-20, except F13 (the new `/add` by MAC). Only the optional button-wiring checks (A16 to A19) are otherwise open, for if a relay is ever wired to a power button.
2. **Spot-check the ESP32** after the shared changes - section B, including B12 and B13.
3. **Exercise the C3's relay and sense pins** - section C. Never done. Do not connect an LED from GPIO2 to ground.
4. **Merge the feature branch into `main`** once B passes. The owner says when.
5. **Real hardware** - section D.
6. **Watch for restarts and slow polls** - section E. The C3 used to restart on the watchdog because a Telegram reconnect could block for 30 s + 120 s; the limits are now 5 s and 8 s under a 30 s watchdog. No slow reconnect has been seen since, so the fix is reasoned, not demonstrated.

### ESP8266: what it has and what it can't do

- Has: the full command set, with four channels, saved relay state (EEPROM), the device registry (LittleFS), `/scan`, restart reason. Wiring, relay polarity and sense pins are per channel in the `ESP8266` block of `config.h` (default: all supply, all active LOW, no sense pins).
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
| A separate `CHANNEL_WIRING` for the C3 | Not needed now that the C3 has five complete channels. |

## How this work has been done

- **Plan or discuss first** for anything that changes behaviour; the owner decides, then it is built. The agreed record is `docs/superpowers/plans/2026-10-04-platformio-multichannel.md`.
- **The owner tests on the board; commits and pushes happen when he says so.**
- **Flashing is fine during a test session** once he has said a board is connected, but check what is wired to it before driving new pins.
- **Questions about the chip or the network are settled by measurement**: a temporary, clearly marked block in `setup()`, read back over serial, then removed. See `docs/build.md`. `tools/serial_log.py` reads a board's serial output and survives the C3's port disappearing on reset.
- **The bot can only be driven from his Telegram account.** Serial shows what the board did, never what Telegram showed him, so say which of the two a claim rests on.
