# Design: OTA update command, `/uptime`, and `/start` reformat

Date: 2026-07-06

## Context

Following Phase 2 (`/extip`, confirmed working on ESP8266 and ESP32-C3), the user asked for recommendations before starting Phase 3 (the NVS device registry). Three items came out of that discussion: a command-gated OTA firmware update capability (previously deferred in Phase 1 as out of scope, now reconsidered since Phase 3 will make this device more valuable and thus more painful to lose remote-update access to), a `/uptime` command, and a better-formatted `/start` help message. A fourth idea (logging unauthorized access attempts) was explicitly dropped — `msg.sender.id != MY_ID` already fully gates every command to one Telegram account, so there's no actual gap to close, just marginal visibility not worth the code.

This is inserted ahead of the original Phase 3 (NVS/network-scan/ARP device registry), which remains a separate, later spec/plan cycle.

## OTA update command

**Library:** `ArduinoOTA`, bundled with both the ESP8266 and ESP32 Arduino cores under the same header and API — no new library install, no per-board branching needed for the core usage.

**Trigger model:** a new `/ota` command, not always-on OTA. `ArduinoOTA.begin()` runs once, unconditionally, in `setup()` (this registers the service/mDNS advertisement — cheap, and there is no reliably safe way across both cores to fully register-then-later-deregister it). The actual service loop call, `ArduinoOTA.handle()`, only runs while a 5-minute window is active. `/ota` starts that window (recording `millis() + 5*60*1000` as the deadline); once the deadline passes, `loop()` stops calling `.handle()` and an OTA attempt against the device from that point goes unserviced. This is the standard, well-documented pattern for time-boxing OTA exposure with this library (there's no reliable cross-core `.end()`/`.stop()` to fully close the listener instead).

**No OTA password** — per the user's explicit choice, accepting that anyone else briefly on the same LAN during the 5-minute window could attempt an OTA push. The window being short and command-gated (only the authorized Telegram user can open it) is the accepted mitigation.

**`/ota` reply:** confirms the window is open and reports the device's current local IP (`WiFi.localIP()`), since Arduino IDE's network-port OTA upload needs to find the device — either via mDNS auto-discovery or, if that fails, the reported IP as a fallback reference.

**Watchdog handling during flashing:** `ArduinoOTA.onStart()` and `.onProgress()` callbacks call the existing `feedWatchdog()` helper (already board-conditional: `ESP.wdtFeed()` on ESP8266, `esp_task_wdt_reset()` on ESP32/C3). This is necessary because flash erase/write during an OTA update can run long enough to trip the watchdog otherwise — a well-documented issue with ESP32 OTA specifically, and cheap insurance on ESP8266 too.

**Telegram notifications:** `onStart()` sends a "OTA update starting..." message (before the transfer begins, while the network is free), and `onEnd()`/`onError()` send a completion or error message afterward. Deliberately **not** sending anything during `onProgress()` (which fires repeatedly through the transfer) — contending with the OTA data transfer for radio/TCP stack time mid-flash, especially on ESP8266's single core, is a real risk not worth taking for a progress ping.

**Out of scope:** OTA password protection, LED/visual indication of OTA-active state, changing the always-on `ArduinoOTA.begin()` call into something more conditional (no safe way to do so per the above).

## `/uptime` command

Reports time since boot, computed from `millis()` and formatted as days/hours/minutes/seconds (e.g. "Uptime: 2d 3h 45m 12s"). `millis()` overflow (~49 days) isn't a practical concern given the existing periodic safety restart already cycles the device roughly every `RESET_TIME` (10 hours).

## `/start` reformat

Commands are grouped into three sections using `<code>` tags for command names (HTML formatting is already enabled bot-wide since Phase 1's `setFormattingStyle(AsyncTelegram2::HTML)`), replacing the current flat list:

```
Welcome to <b>PCman Bot</b>, {name}.
This bot lets you remotely control your computer through an ESP.

<b>Power control</b>
<code>/wol</code> - Send a Wake-on-LAN packet
<code>/hwtog</code> - Toggle the PC's physical power switch
<code>/pwstat</code> - Check the PC's power status

<b>Diagnostics</b>
<code>/ping</code> - Check the PC's network status
<code>/extip</code> - Check the ESP's external IP
<code>/uptime</code> - Check how long the bot has been running
<code>/alive</code> - Check the bot status

<b>ESP controls</b>
<code>/ledon</code> / <code>/ledoff</code> - Toggle the onboard LED
<code>/ota</code> - Enable OTA firmware update mode for 5 minutes
```

No functional change to any existing command — this only restructures the `/start` reply text.

## Testing / verification plan

No automated tests exist for this project (single Arduino sketch, manual hardware verification only). Verification, performed by the user (not this agent — no `arduino-cli` in this environment):

1. Compile for ESP8266 and ESP32-C3 (plain ESP32 remains optional/untested, per existing project status).
2. Send `/start` and confirm the reformatted, grouped help text renders correctly (bold section headers, monospace command names).
3. Send `/uptime` shortly after boot and confirm it reports a small, correct duration.
4. Send `/ota`, confirm the reply includes the device's IP, then attempt an actual OTA upload from the Arduino IDE within the 5-minute window and confirm it succeeds and the device reboots into the new firmware.
5. Confirm an OTA attempt made *after* the 5-minute window has elapsed is not serviced (the upload should fail/time out rather than succeed).
6. Confirm the "OTA update starting..." and completion/error Telegram messages arrive at the expected points.

## Out of scope

- Phase 3 (NVS device registry, network scan, ARP) — remains a separate, later spec/plan cycle.
- Logging or notifying on unauthorized (non-`MY_ID`) message attempts — explicitly dropped by the user as not worth the code, since `MY_ID` already fully gates command execution.
