# 2026-10-20: scan lists fixed on the ESP8266, `/add` by MAC without a sweep (`ad4ac84`)

Committed and flashed on the ESP8266. Native tests: 73 passing; all three environments compile (ESP8266 RAM 46.7%, flash 50.9%).

The README's setup steps now include a command list to paste into @BotFather's `/setcommands`, so Telegram shows a command menu. Adding a command now also means adding it there ([architecture.md](../architecture.md)).

## Fix: scan lists lost on the ESP8266

After `15e614b`, the owner found that `/scan` lists often never arrived. Two causes, both measured over serial (details and the dead ends in [platform-notes.md](../platform-notes.md)):

- **Too little heap.** The TLS client's 16 KB receive buffer left 6 to 8 KB free, and sends stalled and failed below about 5.6 KB. `setBufferSizes(2048, 1024)` on ESP8266 (Telegram accepts the max fragment length extension); free heap after boot is now 22.5 KB.
- **Sending while a poll reply sat unread** fails on the ESP8266. Telegram is no longer polled while a scan runs (all boards; `updatePollPause()` in `main.cpp`, `core/pollpause` with a native test), and commands sent during a scan are discarded, as the owner chose.

Tested by the owner: six scans in a row, all lists arrived (TESTS.md F11); commands sent during a scan are ignored (F12).

## Change: `/add` by MAC without a sweep

At the owner's request, `/add <name> <mac>` no longer runs a 40-second sweep. It saves at once, taking the IP from the last scan's list if the MAC is in it, MAC only otherwise; re-adding replaces the entry, as the other `/add` forms do. The scan job's stop-at-MAC mode is gone. F13 still to run. Not yet run on the ESP32/C3, which share the pause and the new `/add` (checked by B12 and B13). Serial now logs the command name in `[msg]` lines, `[scan]` lines for pause/finish/resume, and free heap at "Setup done".
