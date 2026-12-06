# Tests still to run

Written 2026-10-11. Every test here is open: none has been run on the build it names. Tick items off as they pass; when a section is done, delete it and update [state.md](../state.md) (and [boards.md](boards.md) if a board was flashed).

**Before starting**

- Power **one board at a time**. All three use the same bot token and would compete for messages.
- No board carries the current build yet. Flash the one under test first: `pio run -e <env> -t upload` (`esp8266`, `esp32`, `esp32c3`); see [build.md](build.md).
- Check what is wired to a board before flashing it. Relay pins are driven at boot.
- `/version` after flashing should show today's build date and the right board name.

## A. ESP8266: the new channel build

**A1 to A15 passed on 2026-10-15** (owner, on his board, build `87ea328`).

Relays on GPIO5, 4, 13, 12 = channels 1 to 4. All four are set as supply relays, active LOW, no sense lines (`config.h`, `ESP8266` block).

- [x] A1. After flashing, all four relays are off. `/pwstat` lists four channels, each "relay off".
- [x] A2. `/on 1`: relay 1 closes, reply "Channel 1: relay switched ON."
- [x] A3. `/on 1` again: "Already on", nothing moves.
- [x] A4. `/tog 1` within 5 seconds of A2: refused ("Too soon"). After 5 seconds: relay 1 opens.
- [x] A5. `/on 1`, `/on 2`, `/on 3`, `/on 4` (5 seconds apart is not needed, they are different channels): each closes its own relay and no other. `/pwstat` shows all four ON.
- [x] A6. `/off 3`: only relay 3 opens. `/pwstat 3` shows "relay OFF | supply, no sense line".
- [x] A7. `/restart`: the relays that were on drop briefly and come back. Note roughly how long they are off.
- [x] A8. `/version`: "Last restart: software restart", and a signal figure.
- [x] A9. Unplug the ESP and plug it back in: the same relays come back on. `/version` then says "power-on".
- [x] A10. `/on 5`, `/on 0`, `/on nas`: "Channel must be 1 to 4."
- [x] A11. A bare `/on`, `/off`, `/tog`: a usage line, nothing moves.
- [x] A12. `/hwtog1`: "Unknown command."
- [x] A13. `/help` and `/start` list `/on`, `/off`, `/off -f`, `/tog`, `/pwstat` and no `/hwtog`.
- [x] A14. `/wol`, `/ping`, `/extip`, `/uptime`, `/ledon`, `/ledoff` still work.
- [x] A15. A fast run of eight `/ledon` / `/ledoff`: all are answered and the ESP does not restart.

If the relays act inverted (on when the bot says off), the module is active HIGH: set `RELAY_ACTIVE` for those channels to `ACTIVE_HIGH` and reflash.

Optional, only if a relay will be wired to a power button: set that channel to `WIRING_BUTTON` in `CHANNEL_WIRING`, reflash, then:

- [ ] A16. `/tog 4`: relay 4 closes for half a second and opens.
- [ ] A17. `/on 4` and `/off 4`: refused, "no sense line".
- [ ] A18. `/off -f 4`: relay 4 closes for 5 seconds and opens; the bot stays alive.
- [ ] A19. `/restart` straight after `/tog 4`: relay 4 stays open after boot.

## F. ESP8266: device registry and /scan

**Passed on 2026-10-20** (owner, from Telegram, uncommitted build flashed over USB that day; reported as "the test went fine", not item by item). Before that, over serial: a device saved to LittleFS survived a reset and was removed, ARP resolved the gateway in 11 ms, and a scan of .1 to .30 found 9 hosts in about 5 seconds. The board started with no saved devices, so `/wol` and `/ping` answered "No device selected" until the PC was added and selected.

- [x] F1. `/scan`: a numbered list, about 5 seconds per 30 addresses. (Changed since: commands sent during a scan are now ignored; see F11.)
- [x] F2. `/add pc #<row>` from that list; `/devices` shows it with IP and MAC.
- [x] F3. `/add nas 192.168.1.x` (by IP) and `/add x AA:BB:...` (by MAC; sweeps .1 to .254, then confirms). A MAC that isn't on the network is saved MAC only.
- [x] F4. `/select pc`, then `/wol` and `/ping` act on the PC.
- [x] F5. `/bind pc 1`: then `/on pc`, a bare `/on` and `/off`, and `/pwstat` showing "pc (selected)" on channel 1. `/bind pc 5` is refused (1-4).
- [x] F6. `/unbind pc`: no relay moves; a bare `/on` explains it has no channel.
- [x] F7. `/restart`, then a power cycle: devices, selection and binding are all still there.
- [x] F8. `/remove nas`; `/devices` no longer lists it. Fill up to 10 devices: the 11th is refused.
- [x] F9. `/help`, `/help devices`, `/start`: the ESP32 topics, with "1-4" for channels.
- [x] F10. A fast run of eight commands mixing `/devices`, `/pwstat`, `/ledon`: all answered, no restart (the ESP8266 watchdog is 8 seconds).

Fixed after F passed (2026-10-20): the list often didn't arrive. Two causes, see platform-notes.md: too little heap on ESP8266 (TLS buffers reduced), and sending while a poll reply sat unread (polling paused during a scan).

- [x] F11. Six `/scan` in a row, about 20 s apart: all six lists arrive, polling resumes about 10 s after each (serial `[scan] ... polling resumed after 10042ms`), free heap steady at about 20 KB. Passed 2026-10-20.
- [x] F12. `/alive` sent during a scan: no answer; serial shows `discarded: sent during a scan`. A `/alive` sent after the list arrives is answered. Passed 2026-10-20 (owner).
- [ ] F13. `/add x <mac>` no longer scans (changed 2026-10-20). With a MAC from the last `/scan`: replies at once "Added x: <ip> / <mac>". With a MAC not in it: "Added x with MAC ... only", and `/devices` shows no IP. After `/restart` (the scan list is lost) the same MAC gives MAC only.

A10 and A13 above now read differently: `/on nas` says "No channel or saved device named 'nas'", and `/help` has topics.

## B. ESP32: spot check after the channel code was shared

The channel commands were restructured so the ESP8266 could use them. Behaviour should be identical to what was tested before. Rig: LEDs on relay pins 23, 22, 21, 19, 18; jumpers to ground on sense pins 33, 25, 26, 27, 14.

- [ ] B1. `/version`: pin readings, "Last restart" and the signal, as before.
- [ ] B2. `/pwstat`: five channels, two lines each; bound device names and "(selected)" still shown.
- [ ] B3. `/on 1`, `/off 1`, `/tog 1` (5 seconds apart).
- [ ] B4. With a device selected and bound: a bare `/on` and `/off` act on its channel.
- [ ] B5. With nothing selected (or the selected device unbound): a bare `/on` explains why it did nothing.
- [ ] B6. `/on nas` by device name; `/pwstat nas`.
- [ ] B7. Ground sense 4, then `/on 4` ("Already on"), `/off 4` (half-second press), `/off -f 4` (5-second hold).
- [ ] B8. `/off -f` with no target: usage line saying it never uses the selected device.
- [ ] B9. `/on 1`, `/restart`, `/version`: `1=E`.
- [ ] B10. `/bind`, `/unbind`, `/devices`, `/scan`, `/add x #1` still work.

Carried over from before (never run on the ESP32 since the Telegram reconnect limits went in):

- [ ] B11. A fast run of eight `/ledon` / `/ledoff`: replies keep up, no restart.

Added 2026-10-20 (shared changes made for the ESP8266, kept on all boards by the owner's choice):

- [ ] B12. `/scan` several times in a row: every list arrives; `/alive` sent during a scan gets no answer, one sent after the list does.
- [ ] B13. `/add x <mac>` replies at once: with the IP if the MAC is in the last scan, MAC only otherwise (as F13).

## C. ESP32-C3 Super Mini: relay and sense pins (never exercised)

Carried over; the firmware side was checked over serial but nobody has watched a pin. Relays GPIO4, 3, 1, 0, 2 = channels 1 to 5; sense GPIO20, 10, 6, 5, 7.

**Never connect an LED from GPIO2 to ground.** GPIO2 must not be LOW at reset. A test LED for relay 5 goes from 3.3 V to the pin.

- [ ] C1. `/pwstat`: five channels show a sense reading; 1 to 3 also show a relay state. (Channel 2 may show ON: it was left saved as ON.)
- [ ] C2. `/on 3`, `/off 3`: GPIO1 moves and stays.
- [ ] C3. `/on 1`, `/on 2`: GPIO4 and GPIO3 move.
- [ ] C4. Ground GPIO5, then `/pwstat 4`, `/on 4` ("Already on"), `/off 4` (half-second press on GPIO0), `/off -f 4` (5-second hold).
- [ ] C5. Ground GPIO7, then the same for channel 5, watching GPIO2.
- [ ] C6. Ground GPIO20, 10, 6 in turn: `/pwstat` shows sense ON for channels 1, 2, 3.
- [ ] C7. `/on 1`, `/restart`, `/version`: `1=E` and "Last restart: software restart".
- [ ] C8. Reset the board with a relay module or LED on GPIO2 (LED to 3.3 V): it still boots.
- [ ] C9. B4 to B6 and B10 from the ESP32 list, as a spot check of the shared code.

## D. Real hardware (any board)

Everything so far is LEDs and jumpers, apart from the owner's ESP8266 relay module.

- [ ] D1. `/off -f` really forces a hung machine off, and 5 seconds is long enough for it.
- [ ] D2. A supply relay stays closed through `/restart` with a real load (ESP32, C3). On ESP8266, note what the load does during the drop.
- [ ] D3. Sense polarity and the internal pull-ups suit the real MOSFET circuit (`SENSE_ACTIVE`).
- [ ] D4. Relay polarity suits the real modules (`RELAY_ACTIVE`).
- [ ] D5. `SUPPLY_NC` on a real relay: load on the normally-closed contact, `/pwstat` and `/on`/`/off` read the right way round. Only ever unit-tested.
- [ ] D6. C3: the relay module's input holds GPIO2 HIGH at reset, so the board boots with it attached.

## G. Fixes from the 2026-10-20 code review (any board, ESP8266 first)

Not yet flashed anywhere. They change every board's Telegram code, so section B on the ESP32 should run on a build that includes them.

- [ ] G1. Normal use after flashing: boot message arrives, a few commands answered, `/scan` list arrives. This checks that the patched library reads replies as before.
- [ ] G2. Late commands: unplug the router's WAN cable (or the router) for about 2 minutes, send `/tog 1` and `/alive`, then reconnect. Both answer "Not run: ... was sent N min ago" and relay 1 does not move. Serial shows `refused: too old`.
- [ ] G3. A command sent normally right after G2 runs as usual.
- [ ] G4. `/restart`: the bot restarts once, says "Bot is alive!" once, and doesn't restart again.
- [ ] G5. Optional: if the board is powered while Telegram is unreachable, then the link returns, nothing queued before the boot is run (each one gets a "Not run" reply).
- [ ] G6. ESP32/C3: the boot pin snapshot was reordered (level before output driver). After a power-on, `/version` shows `r` for every relay; after `/restart` with a supply channel on, that channel shows `E` and stays on. LEDs on relay pins don't flicker at power-on.
- [ ] G7. ESP32/C3: `/ping` to a device that is up and to one that is down still answers "connected" / "not connected".

## E. Things to watch rather than run

- [ ] E1. Leave a board running past 10 hours: it restarts itself, comes back, and supply relays are as they were. Never actually waited for.
- [ ] E2. Any unexpected restart: `/version` gives the reason. "watchdog" means something still blocks for 30 seconds (8 on ESP8266).
- [ ] E3. Serial log lines `[slow] Telegram poll blocked for ...ms`: note how long and the signal. The reconnect limits (5 s and 8 s) are reasoned, not yet seen under a bad link. They apply to ESP32/C3 only; the ESP8266 has no such limit and an 8-second watchdog.
