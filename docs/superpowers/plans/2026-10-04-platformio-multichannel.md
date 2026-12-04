# PlatformIO restructure + multi-channel power control — agreed plan

Date: 2026-10-04. Status as of 2026-10-06: **ESP32 complete** and tested by the
owner on a breadboard (LEDs and jumpers, not yet real relays and machines).
ESP32-C3 is next. Sections 3 and 4 and decisions D1, D5, D10 and D11 were
revised along the way; each revision is marked where it applies.

This is the single record of what was decided. If something later seems to
conflict with it, this file wins until the owner changes it — update the file
in the same change.

## 0. Prime constraint: 24/7 unattended operation

The ESP is on permanently with nobody near it. **It must never get stuck or
halt.** Every design choice below is subordinate to that. Concretely:

| # | Rule |
|---|---|
| R1 | Every wait has a deadline. No loop may depend on an external event (Wi-Fi, Telegram, HTTP, ARP, ping) to terminate. |
| R2 | *(Revised 2026-10-06: the run-time watchdog is 30 s on ESP32/C3, because a Telegram reconnect inside the library can block for up to about 15 s even with its timeouts bounded. Our own code still follows the limits below.)* The hardware watchdog stays armed at all times. Any operation that can run longer than ~2 s feeds it inside its own loop. No single command may block `loop()` longer than ~12 s. |
| R3 | Boot never hangs and never reset-loops. Relay pins are driven to their correct level first; the Wi-Fi wait feeds the watchdog and keeps retrying indefinitely without resetting the chip (a reset would glitch relays). |
| R4 | Failure of an external service (Telegram, ipify, NTP, the LAN) may delay a reply but must not stall the loop or change any relay. |
| R5 | A pulse always ends released. There is no code path (early return, error, timeout) that leaves a pulse-mode relay energised. |
| R6 | Storage (NVS) errors fall back to safe defaults — pulse mode, relay released — and never crash. |
| R7 | Malformed input never crashes: all parsing is bounds-checked and covered by native tests. |
| R8 | Reply strings are bounded in size (long lists are chunked) to avoid heap exhaustion and Telegram's 4096-char limit. |
| R9 | The periodic 10 h self-restart stays for now as insurance against heap fragmentation. Replacing it with a health-based restart is deferred (section 7). |

## 1. Repository layout

```
platformio.ini
src/            firmware (Arduino-dependent)
lib/core/       pure logic, no Arduino headers; compiled for the boards and for the PC
test/           native unit tests (Unity), run with `pio test -e native`
legacy/WoL/     the original Arduino sketch, frozen
docs/           detailed documentation
CLAUDE.md       short index + hard rules only
```

- `legacy/WoL/` holds the Arduino sketch as it was, including the 2026-10-04
  bug fixes (HTML escaping, `/scan` range check, full-subnet MAC lookup,
  registry-full reply). It keeps single-relay behaviour and gets no further
  changes.
- ESP32 targets use the pioarduino platform (arduino-esp32 core 3.x).
- ESP32 targets use a larger app partition that still keeps OTA
  (`min_spiffs.csv`). Requires one USB flash.

## 2. Hardware

Relays and sense lines are numbered 1–5 and **never renumbered**.

| Channel | ESP32 relay | ESP32 sense | C3 relay | C3 sense |
|---|---|---|---|---|
| 1 | IO23 | IO33 | GPIO4 | GPIO20 |
| 2 | IO22 | IO25 | GPIO3 | GPIO10 |
| 3 | IO21 | IO26 | GPIO1 | GPIO6 |
| 4 | IO19 | IO27 | GPIO0 | GPIO5 |
| 5 | IO18 | IO14 | GPIO2 | GPIO7 |

*(C3 columns revised 2026-10-06 at the owner's request so that the C3 has
five complete channels. The first version left GPIO9, GPIO8 and GPIO21
unconnected and so had sense 3, sense 4 and relay 5 missing.)*

- C3: GPIO9 and GPIO21 are left unconnected (BOOT strapping pin / boot-log
  pin). GPIO8 stays the status LED. GPIO2, a strapping pin that must not be
  LOW at reset, is used only as the output of button relay 5.
- C3: GPIO20 is a UART pin, so Serial must use USB CDC.
- ESP32: status LED stays on GPIO2.
- ESP8266: unchanged — one relay (GPIO5), one sense (GPIO4), old commands.
- Sense circuit: a MOSFET pulls the GPIO low when the machine's 5 V is present.
  Default is therefore "LOW = powered on", internal pull-up enabled.
- The firmware still supports a channel with a relay only or a sense line
  only (pin `-1` in `config.h`), though neither board needs it now.

## 3. Channel model

*(Simplified by the owner 2026-10-05. The earlier design had run-time
settings via `/chset` and a per-channel pulse/latch mode; both are gone.)*

Channels are first-class and addressable by number. How a channel is wired is
a property of the hardware, so it is **fixed at compile time in `config.h`**
and changed by editing that file and reflashing:

| `config.h` array | Values | Meaning |
|---|---|---|
| `CHANNEL_WIRING` | `WIRING_SUPPLY`, `WIRING_BUTTON` | relay switches the supply / relay is across the power button |
| `RELAY_ACTIVE` | `ACTIVE_LOW`, `ACTIVE_HIGH` | GPIO level that energises the relay |
| `SENSE_ACTIVE` | `ACTIVE_LOW`, `ACTIVE_HIGH` | GPIO level that means "powered on" (`ACTIVE_HIGH` uses the pull-down) |
| `SUPPLY_NC` | `true`, `false` | supply load is on the normally-closed contact: idle relay = ON |
| `RELAY_PINS`, `SENSE_PINS` | GPIO or `-1` | `-1` = that half of the channel is absent |

Current hardware: channels 1-3 are supply relays, channels 4-5 are button
relays, everything active-low, no NC wiring.

The only run-time state is whether each **supply** relay is energised. It is
saved in NVS (`en1`..`en5`, namespace `channels`) and restored first thing at
boot. A button relay is never energised at boot.

## 4. Commands

Targets are a channel number (`3`) or the name of a device bound to a channel.

| Command | Button channel | Supply channel |
|---|---|---|
| `/on [target]`, `/off [target]` | press only if the sense line shows the machine is not already in that state; refused without a sense line | set the relay and keep it |
| `/off -f <target>` | hold the button 5 s (watchdog fed); skipped if the sense line already reads off | same as `/off` |
| `/tog [target]` | press the button, whatever the state | flip the relay |

| Command | Behaviour |
|---|---|
| `/pwstat [target]` | one channel, or all five with bound device, wiring and state. |
| `/bind <name> <1-5>`, `/unbind <name>` | attach / detach a device name to a channel. |
| `/version` | build date and board. |

Removed: `/hwtog` (now `/tog`), `/forceoff` (now `/off -f`), `/chset`.
ESP8266 keeps its old `/hwtog` and `/pwstat`.

Existing commands (`/wol`, `/ping`, `/scan`, `/add`, `/devices`, `/remove`,
`/select`, `/extip`, `/uptime`, `/ota`, `/ledon`, `/ledoff`, `/alive`,
`/start`) stay.

## 5. Rules that resolve the logic conflicts

| # | Decision |
|---|---|
| D1 | **An explicit target always wins; without one, `/on`, `/off` and `/tog` act on the selected device's channel.** If nothing is selected, or the selected device has no channel bound, the command does nothing and says why; it never guesses a channel. **`/off -f` always needs an explicit target** (it is a hard power cut). A bare `/pwstat` lists all five channels and marks the selected device. Every reply names the channel (and device, if bound) it acted on. *(Revised by the owner 2026-10-05: originally no power command fell back to the selection.)* |
| D2 | **Channels work without a device.** Binding a device is only a name. Purely numeric device names are rejected so `3` is never ambiguous. |
| D3 | **`/add <name> <mac>` saves even if the scan finds nothing** (IP left empty), so a machine that is off can still be registered for `/wol`. `/ping` on a device with no IP says so. |
| D4 | **`/off` on a button channel is a request, not a guarantee.** No fixed 3 s wait-then-report. `/off -f` exists for hung machines. |
| D5 | ~~Settings changes never switch a load.~~ **Obsolete 2026-10-05:** channel settings are compile-time, so there are no run-time settings changes. |
| D6 | **Per-channel cooldown of 5 s** between relay actions; a second command inside it is refused with a message. |
| D7 | **Removing or unbinding a device never moves a relay.** A channel can be bound to at most one device; binding an occupied channel is refused. |
| D8 | **Missing half of a channel:** no relay → power commands refuse. Button channel with no sense → `/on` and `/off` refuse and point to `/tog`; `/pwstat` says "state unknown". Supply channel with no sense → `/pwstat` reports the relay state only. |
| D9 | **Supply channels report both facts** when they exist: the relay state and what the sense line reads. |
| D10 | ~~OTA requires a password.~~ **Dropped by the owner 2026-10-04:** OTA stays without a password. The window can only be opened through the bot, which is locked to one chat. |
| D11 | **Relay state across resets:** supply relays are restored as the first thing at boot, and every relay pin is latched with ESP32 pad hold after each change so a software restart does not let it float. Verified on the ESP32 on 2026-10-05 (see `docs/platform-notes.md`). A power cycle or a press of the EN/reset button still releases the pins, so a supply that must never blip is wired through the normally-closed contact (`SUPPLY_NC`). |

## 6. Stages

Work happens on a branch. **Nothing is committed until the owner has tested
that stage on hardware and says so.**

1. **Restructure, no behaviour change.** Legacy folder; PlatformIO project in
   root; `lib/core/` extraction of existing pure logic with native tests; docs
   split and light `CLAUDE.md`; larger partition. Build all three boards, run
   native tests. Owner flashes and confirms it behaves as before. Commit.
2. **Channels.** Sections 2–5, R3 boot changes, `/version`,
   reply chunking. Native tests for all channel logic and parsing. Build all
   three boards. Owner tests on the new board. Commit.

## 6a. Found during stage 1 hardware testing

- Boot watchdog: `setup()` now runs under a 60 s watchdog, 8 s afterwards
  (C3 was reset-looping at boot). Done in stage 1.
- **Open for stage 2:** AsyncTelegram2 reconnects with a blocking TLS connect
  inside `loop()`, under the 8 s watchdog. A slow reconnect resets the chip,
  which under R3/R4 must not disturb latched relays. Options: bound the TLS
  handshake timeout below the watchdog, or make relay state survive a
  watchdog reset (restore-first boot plus pin hold). Decide before building
  latch mode.
- Two boards running the same bot token at once compete for messages. Test
  one board at a time, or give each its own token.

## 6b. Added during stage 2 (2026-10-05)

- `/pwstat` (all channels), `/scan` and `/devices` reply as numbered plain
  lines (two lines per entry for `/pwstat` and `/devices`, ` | ` between
  fields on one line). Monospace tables were tried
  and dropped: the owner's Telegram client does not show code blocks in a
  fixed-width font, so padded columns don't align. `/scan` rows show the
  name of any saved device with that MAC.
- `/add <name> #<row>` saves a row of the last `/scan`. The scan list is RAM
  only.
- `/start` is a short greeting; `/help` and `/help <power|net|devices|esp>`
  carry the full list.
- Unknown commands get a reply instead of silence.
- `/restart` restarts the ESP. `/version` also reports what the relay and
  sense pins read at the last boot.
- At boot with no Wi-Fi, the join is retried in place every 30 s; the chip is
  restarted only after 10 minutes.
- `/scan` and `/add <name> <mac>` run in the background (2026-10-06): the
  command replies at once and the result follows as a separate message. This
  restores rule R2, which the paced 39 s full-range scan had broken.
- **Resolved 2026-10-06** (was open): AsyncTelegram2's blocking reconnect.
  The TLS client's connect and handshake timeouts are now bounded and the
  run-time watchdog raised to 30 s; see `docs/platform-notes.md`. Original
  note: AsyncTelegram2's blocking reconnect under the 8 s watchdog
  (section 6a). Pad hold was verified through a watchdog reset on the
  ESP32, so this is now a brief outage of the bot rather than a relay risk.

## 6c. ESP32-C3 (2026-10-06)

- **Pin map revised by the owner's request** so the C3 has five complete
  channels: relays GPIO4, 3, 1, 0, 2 and sense GPIO20, 10, 6, 5, 7. This
  supersedes the C3 columns of the table in section 2 (which had GPIO9, 8
  and 21 left unconnected and three half-channels). GPIO2 is a strapping
  pin, used only as the output of a button relay.
- Pad hold verified on the C3 across a software restart and a watchdog
  reset.
- Watchdog restarts while idle-polling were traced to the Telegram
  library's blocking reconnect and fixed (section 6b, platform notes).
- Slow replies to a run of commands were traced to one message per 3 s
  poll and fixed with faster polling while in use.
- `/version` reports the reason for the last restart and the signal.
- **Not done:** the C3's relay and sense pins have not been exercised with
  LEDs or hardware, and the ESP32 has not been reflashed with these changes.

## 6d. ESP8266 with a 4-relay module (2026-10-11)

This replaces the two "ESP8266 unchanged" lines in sections 2 and 4. Agreed
with the owner:

- The ESP8266 uses the shared channel model with **four channels**
  (`CHANNEL_COUNT` in `config.h`; `core::Channels` takes a count). Relays on
  GPIO5, 4, 13, 12. Wiring, relay polarity and sense polarity are per channel
  in `config.h`, as on the other boards. Default: all supply, all active LOW,
  no sense pins.
- Same commands: `/on`, `/off`, `/off -f`, `/tog`, `/pwstat`. The target is a
  channel number and is required, since there is no registry. `/hwtog` is
  gone.
- Supply relay state is saved (EEPROM flash sector) and restored at boot.
- `/version` shows the restart reason.
- **Not brought over:** the device registry, `/bind`, `/scan`. The owner chose
  to stop here for now.
- **Hardware limits, accepted:** no pad hold, so an energised relay drops at
  every reset until boot restores it (R-rules about relays not moving across a
  restart cannot be met on this chip); one spare sense-capable pin (GPIO14).

**Extended 2026-10-15 to 2026-10-20: the registry came over after all.**
Agreed with the owner: the ESP8266 gets the same command set as the ESP32
boards (`/add`, `/devices`, `/remove`, `/select`, `/bind`, `/unbind`,
`/scan`, `/wol` and `/ping` on the selected device, device names in
`/pwstat`, `/help` topics), with the same 10-device limit. `MAC_ADDR` and
`PC_IP` are retired from `secrets.h`. The registry is stored on LittleFS
through a `Preferences` stand-in (`file_prefs.*`, format in `core/kvtext`).
Checked over serial first, then tested by the owner from Telegram on
2026-10-20 (TESTS.md section F).

**Decided 2026-10-20, all boards:**

- Telegram is not polled while a scan runs, and commands sent during a
  scan are discarded, not run late (owner's choice over answering them
  afterwards). Needed on the ESP8266, whose TLS client can't send while a
  reply sits unread; kept shared so every board behaves the same.
- `/add <name> <mac>` no longer sweeps the network: it takes the IP from the
  last scan's list if the MAC is in it, and saves the MAC alone otherwise.
  Re-adding replaces the entry; no special case for keeping an old IP.
- ESP8266 TLS buffers reduced to 2 KB / 1 KB (max fragment length), which
  took free heap from about 8 KB to 22 KB.

**Decided 2026-10-20 after a code review, all boards:**

- AsyncTelegram2 2.3.4 is vendored in `lib/AsyncTelegram2/` with a fix to
  its reply reader, which could loop for ever (see platform-notes.md).
- A message older than 60 s on arrival is not run; the owner gets a reply
  saying so, with its age (owner's choice of limit and reply). This applies
  to every command, not only power commands.
- The boot drain stops after 30 s in all; `/restart` confirms its own
  message before restarting.

## 7. Deferred (not in this round)

- Power-change notifications when a sense line changes.
- Health-based restart instead of the fixed 10 h restart.
- **Hostnames in `/scan`.** Probed from a PC on the owner's LAN on 2026-10-05:
  of 11 live hosts, 0 answered a NetBIOS name query and 1 answered an mDNS
  reverse lookup; the router does not answer reverse DNS. Low yield on this
  network, so only saved-device names are shown for now.
- Verify pad hold on the ESP32-C3. (Verified on the ESP32 across both a
  software restart and a watchdog reset.)
- Inline keyboard buttons.
