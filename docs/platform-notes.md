# Platform notes: bugs already found and fixed

Each of these cost real debugging time. Don't reintroduce them.

## `/ping` must not use `ESPping` on ESP32/C3

`ESPping` crashes on modern arduino-esp32 cores with an lwIP assertion:
`assert failed: sys_untimeout ... Required to lock TCPIP core functionality!`

ESP32/C3 use ESP-IDF's native `ping_sock` API directly. ESP8266 still uses `ESPping` and is unaffected.

## Every bot message is parsed as HTML

`setFormattingStyle(AsyncTelegram2::HTML)` is set once in `telegram_bot.cpp`. Any literal `<`, `>` or `&` in a message makes Telegram **silently reject the whole message** — the user just gets no reply.

- Literal text in the source must be written as `&lt;`, `&gt;`, `&amp;`.
- User-supplied text echoed back must be validated (`core::isValidDeviceName`, `core::isValidMac`) or escaped (`core::htmlEscape`).
- Check this in every new command that echoes anything the user typed.

## ARP: both lwIP calls need the TCPIP core lock

`arp.cpp` wraps **both** `etharp_request()` and `etharp_find_addr()` in `LOCK_TCPIP_CORE()`/`UNLOCK_TCPIP_CORE()`. A reference library (`esp32ARP`) only locks the request. The MAC bytes are copied into a local buffer *while the lock is still held*, because `etharp_find_addr()`'s output pointers reference lwIP's internal ARP table.

**ESP8266:** the same two lwIP calls work, with no lock: lwIP runs on the loop thread there, so the lock macros are empty. There is no ESP-NETIF; the station interface is found by matching `WiFi.localIP()` against `netif_list`, falling back to `netif_default`. Measured on 2026-10-20: the gateway resolved in 11 ms, and a paced sweep of .1 to .30 took about 5 seconds, the same pacing as the ESP32.

## ESP8266 device registry is on LittleFS

The ESP8266 has no NVS, so `file_prefs.cpp` stores each `Preferences` namespace as a text file. The board's flash layout (`eagle.flash.4m1m.ld`) leaves a 1 MB file area; LittleFS formats it on the first mount, so the list starts empty after the first flash with this build. Measured on 2026-10-20: saving a device 241 ms (the file is rewritten), selecting 91 ms, removing 35 ms; the device survived a reset. Each write goes to `.tmp` and is renamed over the old file, so a power cut leaves either the old table or the new one.

## The boot-time message backlog is discarded on purpose

Messages sent while the bot was offline are drained and dropped in `setupTelegramBot()`. Otherwise a stale command (a power toggle, say) runs automatically on every boot. AsyncTelegram2 polls asynchronously, so the drain waits for 5 continuous seconds of silence rather than stopping at the first empty poll. Anyone can message the bot, so the drain also stops after 30 s in all (`BOOT_DRAIN_MAX_MS`); before that limit, a message every few seconds would have held `setup()` for ever with the watchdog fed.

The drain only works if Telegram is reachable at boot. Since 2026-10-20, `loop()` also refuses any message older than `MAX_MESSAGE_AGE_S` (60 s) by Telegram's timestamp and tells the owner, with the age (`core/msgage`). This covers commands queued during a WAN outage while the bot runs, a command resent because no reply came, and a backlog the drain missed. While the clock is unset (before NTP), nothing is refused. `/restart` keeps polling during its 2 s wait, so Telegram registers the command as delivered and doesn't send it again after the reboot.

## Wi-Fi auto-reconnect is not trusted

The core's auto-reconnect has version-dependent gaps. `loop()` checks `WiFi.status()` every 30 s and calls `WiFi.reconnect()` as a second line of defence.

## A `ping.h` in `src/` breaks the ESP8266 build

PlatformIO puts `src/` on the include path ahead of the SDK, so a local `ping.h` shadows the ESP8266 SDK's `<ping.h>`, which `ESPping` includes. The error is `'ping_option' does not name a type`. Avoid naming project headers after SDK headers.

## Setup can outlast an 8-second watchdog

Seen on the ESP32-C3 on 2026-10-04: the chip reset in a loop about 8 s after boot, with the task watchdog naming `loopTask`. `setup()` never fed the watchdog during the Wi-Fi wait, and `bot.begin()` (blocking TLS connect plus a reply wait of up to 10 s inside AsyncTelegram2) can't be fed at all. A slow Wi-Fi join plus a slow connect exceeded 8 s. Fixed by running `setup()` under a 60 s boot watchdog and switching to 8 s afterwards. Which call was the slow one was not pinned down; after the fix `bot.begin()` measured about 1 s on both boards.

The same library call also runs when the bot reconnects at run time. That is the next section.

## A Telegram reconnect can block the loop for a long time

Seen on the ESP32-C3 on 2026-10-06, and very likely the cause of an unexplained restart on the ESP32 on a weak link the day before: the board restarted while only `/ledon` and `/ledoff` were being sent, and `/version` reported the task watchdog. The handlers themselves ran in 2-3 ms.

`bot.getNewMessage()` reconnects when the connection to Telegram has dropped, by calling `connect()` on the TLS client. In arduino-esp32's `NetworkClientSecure` that call blocks, with defaults of **30 s** for the TCP connect and socket I/O and **120 s** for the TLS handshake. Under an 8 s watchdog, any reconnect slower than 8 s reset the chip.

What the firmware does now:

- `secured_client.setTimeout(TELEGRAM_IO_TIMEOUT_MS)` (5 s; milliseconds) and `secured_client.setHandshakeTimeout(TELEGRAM_HANDSHAKE_TIMEOUT_S)` (8 s; **seconds**, note the different unit).
- The run-time watchdog is 30 s, above DNS + connect + handshake.
- `loop()` logs `[slow] Telegram poll blocked for ...ms` whenever a poll takes over 2 s.

A failed reconnect now costs a pause of a few seconds and a retry, not a restart. Relay pins were already safe across a watchdog reset because of pad hold. If `WDT_RUN_TIMEOUT_S` is ever lowered, lower these two limits with it.

## AsyncTelegram2 is vendored with a fix to its reply reader

Found in code review on 2026-10-20; it has not been seen on a board. In AsyncTelegram2 2.3.4, `getUpdates()` reads the reply body with `for (t = millis(); (millis() - t > 1000) || pos < len;)`. The time test is inverted: once a body takes over a second to arrive, the loop never ends, even after the last byte. It also never checks `connected()`, so a link that drops mid-body spins it too. On ESP32/C3 that ends in a watchdog reset. On the ESP8266 the TLS client's `available()` yields, which probably keeps the watchdog fed, so the board would hang until it is power-cycled. That was not measured. The header loop above it can also spin while the socket stays open and no line completes.

The library now lives in `lib/AsyncTelegram2/` (MIT, licence file kept) instead of `lib_deps`, and `ArduinoJson` is listed in `lib_deps` itself. The changes are marked `PATCHED` in `AsyncTelegram2.cpp`:

- **Body:** the reader stops after 1 s with no new byte, or when the link closes.
- **Headers:** an empty read (a timeout) ends the header loop.
- **Incomplete reply:** the reader drops the connection and returns false, so the next poll reconnects cleanly instead of reading the rest of a half-read reply.

To upgrade the library, take the new upstream copy and re-apply the patch, or check that upstream has fixed the loop.

## Plain HTTP can be hijacked by the ISP

Seen on 2026-10-04 on a TE Data line: every plain-HTTP request got `307 Temporary Redirect` from a middlebox to an ISP notice page, so `/extip` (then plain HTTP to api.ipify.org) reported failure. HTTPS and UDP were unaffected. `/extip` now uses STUN. Don't add new features that depend on plain HTTP to the internet.

## Relay pins are latched with pad hold

A reset returns every GPIO to a floating input until `setup()` runs, which would drop an energised relay for a moment. `channels_hw.cpp` therefore calls `gpio_hold_en()` on each relay pin after every change.

- **Verified on the ESP32 on 2026-10-05:** a pin latched LOW stayed LOW through `ESP.restart()`; a write to it was ignored until `gpio_hold_dis()`.
- **A held pin ignores `pinMode` and `digitalWrite`.** To change it: write the new level, then `gpio_hold_dis()` (the pin takes the already-written level, so it never floats), then `gpio_hold_en()` again. `driveRelay()` does exactly this; keep that order.
- **Hold is not expected to survive power-on or the EN/reset button**, which reset the RTC domain that stores the latch. Not tested with a relay energised.
- **Also verified through a watchdog reset** (2026-10-05): a relay pin latched energised, the loop deliberately hung, the task watchdog reset the chip, and the pin was still energised at the next boot.
- **Consequence for button relays:** if the chip resets in the middle of a press, the button stays pressed through the reset until `setupChannels()` releases it, which is the first thing `setup()` does. A button relay is never left energised after boot.
- **Verified on the ESP32-C3 too** (2026-10-06), through both a software restart and a watchdog reset.
- **Reading a relay pin at boot with a pull-up proves nothing.** Anything on the pin (an LED, a relay module input) can outweigh the weak internal pull. The boot snapshot instead writes the released level and reads back: a latched pad ignores the write.

## ARP requests sent in a burst mostly go unanswered

Seen on the owner's network on 2026-10-05: `/scan` missed a wired host (`.9`) that `/ping` reached. The scan sent 8 ARP requests back to back, waited 300 ms, read the table, and moved on. Measured on the ESP32, with the ARP cache cleared before each run:

- A single request to `.9` was answered 15 times out of 15, within 10–40 ms.
- In bursts of 8, hosts after the first few were missed about half the time, differently on every run. Spacing requests 20 ms apart was no better.
- At one request every 150 ms, the wired hosts were found on every run.
- Wi-Fi clients answer more slowly (110–390 ms measured) and a sleeping phone sometimes not at all.

The cause was not pinned down; the pattern fits something on the network limiting how fast broadcast frames are forwarded. The scan now sends one request every 150 ms and looks for each answer for 600 ms. This is slower (about 8 s for 50 addresses, 39 s for 254) but reliable, and it runs as a job, so `loop()` is never blocked (Telegram is not polled meanwhile; see below). The numbers are from one network; `ARP_REQUEST_GAP_MS` and `ARP_REPLY_WAIT_MS` in `config.h` are the knobs.

## `ping_sock: send error=0` means the target is absent

ESP-IDF's ping prints `E ping_sock: send error=0` twice during a `/ping` of a host that is not on the network. Checked on the ESP32 on 2026-10-06: pinging the gateway printed nothing; pinging two unused addresses printed it for the 4th and 5th packet each time. lwIP queues at most 3 packets (`ARP_QUEUE_LEN`) while it waits for the target's MAC, so with no ARP answer the first three are queued and the last two are refused. It is noise, not a fault, and `/ping` correctly reports "not connected".

## One Telegram message per poll

AsyncTelegram2 asks for `"limit":1` on every `getUpdates`, so the bot receives at most one message per polling interval. At the original 3 s interval, a run of commands queued up: a capture on 2026-10-06 shows messages arriving 6, 9, 14 ... 27 seconds after they were sent, each handled in 2-3 ms. `loop()` now switches to `BOT_FAST_MTBS` (500 ms) for `BOT_FAST_WINDOW_MS` (30 s) after any message and back to `BOT_MTBS` (3 s) when idle. With that, a burst was handled at several commands per second with no poll taking over 150 ms.

## ESP8266: the TLS buffer used most of the RAM

With the ESP8266 core's default TLS buffers (16 KB receive, about 0.6 KB send) the bot had only 6 to 8 KB of heap left once connected. That was enough for replies, but not reliably: on 2026-10-20 a scan's result (a ~700-byte request) was sent with 5.5 KB or less free and the write stalled for about 10 s, after which the connection was dropped and the message lost. With 5.7 KB or more it went out in about 200 ms. Each scan left a little less heap, so in practice only the first scan after a boot delivered its list. The library's 2 KB request buffer also failed to allocate (`OOM: 0 -> 2064 bytes` in a debug build). An earlier crash (Exception 29, a null write inside the SDK's Wi-Fi code during a Telegram reconnect) was most likely the same shortage.

`api.telegram.org` accepts the TLS max fragment length extension (checked with `openssl s_client -maxfraglen 512 -tlsextdebug`), and BearSSL requests it when its receive buffer is smaller than 16 KB. `telegram_bot.cpp` now calls `setBufferSizes(TELEGRAM_TLS_RX_BYTES, TELEGRAM_TLS_TX_BYTES)` (2048, 1024) on ESP8266. Free heap after boot went from about 8 KB to 22.5 KB, stayed at about 20 KB through six scans in a row, and all six lists arrived. The boot line "Setup done. Free heap: ..." shows it.

## A background message must not be sent while a reply sits unread

The ESP8266's TLS client refuses to write while the connection holds received data that hasn't been read (`WiFiClientSecureBearSSL.cpp`, "_run_until: Fatal protocol state"). A reply to a command is always sent right after the poll that brought the command has been read, so it never meets this. A scan result is sent whenever the job ends, and on 2026-10-20 one was lost with 415 unread bytes (a poll reply) on the connection; the next, with 0, went out. So Telegram is not polled while a scan runs (see the scan conventions in architecture.md): only replies already on their way can arrive, and `loop()` keeps reading them. The pause also discards commands sent during the scan, which the owner preferred to running them late.

AsyncTelegram2 resets the connection after ten polling intervals without any reply. During the pause the interval is set to an hour, and polling resumes `POLL_RESUME_DELAY_MS` (2 s) after the scan, once the answer to the result has been read, so that check doesn't fire straight away and force a reconnect.

Things ruled out on the way, so they don't need checking again: Telegram does not close an idle keep-alive connection within 20 s (probed from a PC); the router stayed in the ESP's ARP table during scans; the ESP stayed reachable on the LAN through two scans (130 of 130 pings answered). Once that day the ESP was unreachable from the LAN for several minutes, across a reboot, after many scans and failed reconnects; it came back after a reflash. That was not explained.

## The "Unable to connect" line at every ESP8266 boot

The first connect at boot fails with "Certificate is expired or not yet valid": NTP hasn't set the clock yet, so the certificate dates can't be checked. The library retries and the second attempt connects. Harmless.

## ESP32-C3 Super Mini pins

The header exposes GPIO0-10, 20 and 21. GPIO9 (BOOT button; LOW at reset = download mode) and GPIO21 (the ROM prints the boot log on it) are unused, and GPIO8 is the onboard LED. GPIO2 is a strapping pin that must not be LOW at reset: it is used only as a relay output (relay 5, a button relay), never as a sense input, and nothing may pull it to ground. The five sense inputs are on pins with no boot role (20, 10, 6, 5, 7). The reasoning is repeated next to the pin arrays in `config.h`.

## Power saving is deliberately not used

The device is mains-powered and always on. Modem or CPU sleep would trade responsiveness for negligible savings.
