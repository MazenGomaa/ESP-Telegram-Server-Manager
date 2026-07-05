# Design: `/extip` external IP command (Phase 2 of feature development)

Date: 2026-07-06

## Context

This is Phase 2 of the three-phase feature roadmap for the WoL Telegram bot (Phase 1: migrated to AsyncTelegram2, confirmed working on ESP8266 and ESP32-C3; Phase 3: NVS-backed device registry with network scanning/ARP). Each phase is its own spec/plan/implementation cycle with a hardware-testing gate before moving to the next.

The user wants a new command that reports the external (public/WAN) IP address of the network the ESP is connected to. `WoL.ino` already contains a commented-out, unused `getExternalIP()` function that hit `api.ipify.org` over HTTPS with `client.setInsecure()` (skipping certificate validation) — this phase revives that idea as a real command, but changes the transport.

## Transport decision: plain HTTP, not HTTPS

Three options were discussed: full cert-validated HTTPS, HTTPS with `setInsecure()` (matching the old dead code), and plain HTTP. **Plain HTTP was chosen**, for reasons specific to this device's long-term unattended operation:

- **No cert-expiry maintenance risk.** A bundled root CA for a second host (ipify's CA differs from Telegram's) would need periodic rotation as CAs expire — a real risk for a device that's remote/isolated and hard to re-flash, per the project's original motivation ("completely remote and isolated server").
- **Lower memory pressure over long uptimes.** Every TLS handshake costs meaningful RAM, especially on ESP8266; repeating this on every `/extip` call over weeks/months increases heap fragmentation risk. Plain HTTP avoids TLS entirely for this call.
- `api.ipify.org` has supported plain HTTP for years, so this isn't a fragile choice.

This only applies to the new `/extip` command's connection to ipify — it does not change anything about the existing, already-decided strict TLS validation for the Telegram bot connection itself.

## Command

New command: **`/extip`**. Follows the existing two-message reply pattern used by `/ping`: the bot first replies "Checking external IP....", then sends a second message with the result (the IP address, or a friendly error message if the lookup failed).

## Implementation

**New function: `getExternalIP()`**, mirroring the existing `pingPc()` pattern — a blocking helper function called synchronously from the command handler, returning a `String`.

- Uses a plain `WiFiClient` (not `WiFiClientSecure`) to connect to `api.ipify.org` on port 80.
- No per-board branching needed: unlike `/ping` (which required ESP8266 vs. ESP32/C3 branches due to the ESP-IDF lwIP TCPIP-core-lock issue found in Phase 0), a plain `WiFiClient` socket doesn't hit that class of problem on any of the three boards — this is a single shared implementation.
- Sends `GET / HTTP/1.0\r\nHost: api.ipify.org\r\nConnection: close\r\n\r\n`. HTTP/1.0 avoids chunked transfer encoding (the same reasoning `AsyncTelegram2` itself uses internally for its own requests), keeping response parsing simple.
- Parses the response by skipping HTTP headers up to the blank line, then reading the remaining body as the IP address string, trimming any trailing whitespace/newline.
- Bounded wait loop (a few seconds) for both the initial connection and the response, feeding the watchdog throughout — matching the discipline already used in `pingPc()`'s ESP32 branch and the boot-backlog-flush loop from Phase 1.
- On connection failure or timeout, returns a friendly error string (e.g. "Could not reach IP lookup service") instead of hanging or crashing — the command handler sends this as the second reply, same as a successful lookup.

**Command handler:** a new `else if (text == "/extip")` branch in `handleNewMessage`, sending "Checking external IP...." then `bot.sendMessage(msg, getExternalIP())`.

**`/start` help text:** gets a new line documenting `/extip`.

**Cleanup:** the commented-out dead `getExternalIP()` block at the bottom of `WoL.ino` is deleted — it's superseded by this real implementation and would otherwise sit as confusing stale reference code alongside it.

## Testing / verification plan

No automated tests exist for this project (single Arduino sketch, manual hardware verification only). Verification, performed by the user (not this agent — no `arduino-cli` in this environment):

1. Compile for ESP8266 and ESP32-C3 (plain ESP32 remains optional/untested, per existing project status).
2. Send `/extip` and confirm the reported IP matches the network's actual external IP (checkable independently via a browser on the same network).
3. Confirm the two-message reply pattern ("Checking external IP...." then the result) matches `/ping`'s existing UX.
4. Test the failure path if practical (e.g., temporarily blocking outbound port 80 to ipify.org, or disconnecting WAN) to confirm the friendly error message appears rather than a hang or crash — this is optional/best-effort since it requires deliberately breaking network access.
5. Confirm `/start` now lists `/extip` in its help text.

## Out of scope

- Any change to the Telegram bot connection's TLS handling (stays strictly validated, per Phase 1).
- Any change to `/ping`, Wake-on-LAN, GPIO/relay logic, watchdog handling, or the `config.h`/`secrets.h` split.
- Caching or rate-limiting repeated `/extip` calls — every invocation performs a fresh lookup.
- Phase 3 (NVS device registry, network scanning, ARP) — a separate spec/plan cycle.
