# `/extip` External IP Command Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a `/extip` Telegram command that reports the ESP's network's external (WAN) IP address, replacing the dead commented-out `getExternalIP()` code with a real, robust implementation.

**Architecture:** A new `getExternalIP()` function using a plain `WiFiClient` (no TLS) to hit `api.ipify.org` over HTTP/1.0, with bounded wait loops and watchdog feeding throughout. No per-board branching is needed — unlike `/ping`, a plain `WiFiClient` socket doesn't hit the ESP32 lwIP TCPIP-core-lock issue found in Phase 0, so this is a single shared implementation across ESP8266/ESP32/ESP32-C3.

**Tech Stack:** `WiFiClient` (already available via the existing `ESP8266WiFi.h`/`WiFi.h` includes — no new library needed).

## Global Constraints

- Plain HTTP only — no TLS/certificate handling for this feature (per spec, chosen for long-term unattended-operation robustness: no cert-expiry risk, lower memory pressure than repeated TLS handshakes).
- Must not change anything about the Telegram bot connection's TLS handling, `/ping`, Wake-on-LAN, GPIO/relay logic, watchdog handling, or the `config.h`/`secrets.h` split (per spec, out of scope).
- On connection failure or timeout, return a friendly error string ("Could not reach IP lookup service") rather than hanging or crashing (per spec).
- The command follows the existing two-message reply pattern used by `/ping`: an immediate "Checking external IP...." message, then a second message with the result.
- No automated test harness exists; verification is manual, performed by the user on real hardware. **Do not attempt to compile this yourself** — no `arduino-cli` in this environment.
- Design reference: `docs/superpowers/specs/2026-07-06-extip-command-design.md`.

---

### Task 1: Implement `getExternalIP()`, replacing the dead commented-out code

**Files:**
- Modify: `WoL.ino` (replaces the commented-out `getExternalIP()` block at the end of the file)

**Interfaces:**
- Consumes: `feedWatchdog()` (existing helper, unchanged).
- Produces: `String getExternalIP()` — a blocking function returning either the external IP address as a string, or the literal string `"Could not reach IP lookup service"` on failure. Task 2 calls this exact function name/signature.

**Why the two separate wait loops:** the first loop waits (with a timeout) for the initial HTTP response to start arriving after the request is sent; the second loop reads the response body line-by-line until the connection closes or its own timeout elapses. Both feed the watchdog on every iteration, matching the discipline already used elsewhere in this file (`pingPc()`'s ESP32 branch, the boot-backlog flush in `setup()`).

- [ ] **Step 1: Replace the commented-out dead code block at the end of `WoL.ino`**

Find (the entire commented-out block, currently the last lines of the file):
```cpp
// String getExternalIP() {
//   WiFiClientSecure client;
//   client.setInsecure(); // Use this if you don't want to verify the certificate
  
//   const char* host = "api.ipify.org";
//   const int httpsPort = 443;
  
//   if (!client.connect(host, httpsPort)) {
//     Serial.println("Connection to api.ipify.org failed");
//     return "Connection failed";
//   }
  
//   client.print(String("GET / HTTP/1.1\r\n") +
//                "Host: " + host + "\r\n" + 
//                "User-Agent: ESP8266\r\n" + 
//                "Connection: close\r\n\r\n");
  
//   while (client.connected() && !client.available()) {
//     delay(10);
//   }
  
//   String line;
//   while (client.available()) {
//     line = client.readStringUntil('\r');
//   }
  
//   int index = line.indexOf('\n');
//   if (index > 0) {
//     line = line.substring(index + 1);
//   }
  
//   return line;
// }
```

Replace with:
```cpp
String getExternalIP() {
  WiFiClient client;

  if (!client.connect("api.ipify.org", 80)) {
    return "Could not reach IP lookup service";
  }

  client.print(String("GET / HTTP/1.0\r\n") +
               "Host: api.ipify.org\r\n" +
               "User-Agent: ESP-WoL-Bot\r\n" +
               "Connection: close\r\n\r\n");

  unsigned long requestStart = millis();
  while (client.connected() && !client.available() && millis() - requestStart < 5000) {
    feedWatchdog();
    delay(10);
  }

  if (!client.available()) {
    client.stop();
    return "Could not reach IP lookup service";
  }

  bool headersEnded = false;
  String ip = "";
  unsigned long readStart = millis();
  while ((client.connected() || client.available()) && millis() - readStart < 5000) {
    if (client.available()) {
      String line = client.readStringUntil('\n');
      line.trim();
      if (!headersEnded) {
        if (line.length() == 0) headersEnded = true;
      } else {
        ip += line;
      }
    }
    feedWatchdog();
  }

  client.stop();

  ip.trim();
  if (ip.length() == 0) {
    return "Could not reach IP lookup service";
  }
  return ip;
}
```

- [ ] **Step 2: Verify**

Run: `grep -n "getExternalIP\|WiFiClientSecure client;\|api.ipify.org" WoL.ino`
Expected: `getExternalIP` appears once (the new function definition — Task 2 will add a second, calling, reference). `WiFiClientSecure client;` has zero matches (the dead code's local secure client is gone; this is distinct from the existing global `secured_client` used by the bot, which must still appear elsewhere in the file unchanged). `api.ipify.org` appears twice (the `client.connect(...)` call and the `Host:` header).

Run: `grep -n "^//" WoL.ino`
Expected: no matches — the commented-out dead code block is fully removed (this file has no other commented-out lines).

---

### Task 2: Add the `/extip` command branch and update `/start` help text

**Files:**
- Modify: `WoL.ino` (inside `handleNewMessage`)

**Interfaces:**
- Consumes: `getExternalIP()` (Task 1), `bot.sendMessage(const TBMessage&, const String&)` (existing, from the Phase 1 migration).
- Produces: none consumed by later tasks — this is the last functional change for this feature.

- [ ] **Step 1: Add the `/extip` branch after the existing `/ping` branch**

Find:
```cpp
  else if (text == "/ping") {
    bot.sendMessage(msg, "Pinging PC....");
    bot.sendMessage(msg, pingPc());
  }
  else if (text == "/ledon") {
```

Replace with:
```cpp
  else if (text == "/ping") {
    bot.sendMessage(msg, "Pinging PC....");
    bot.sendMessage(msg, pingPc());
  }
  else if (text == "/extip") {
    bot.sendMessage(msg, "Checking external IP....");
    bot.sendMessage(msg, getExternalIP());
  }
  else if (text == "/ledon") {
```

- [ ] **Step 2: Add `/extip` to the `/start` help text, between `/ping` and `/hwtog`**

Find:
```cpp
    welcome += "/ping : Check the PC's network status\n";
    welcome += "/hwtog : Toggle the PC's HW power switch\n";
```

Replace with:
```cpp
    welcome += "/ping : Check the PC's network status\n";
    welcome += "/extip : Check the ESP's external IP\n";
    welcome += "/hwtog : Toggle the PC's HW power switch\n";
```

- [ ] **Step 3: Verify**

Run: `grep -n "\"/extip\"\|getExternalIP()" WoL.ino`
Expected: `"/extip"` appears twice (the command-branch condition and the help-text line, as a substring of `/extip : Check...`); `getExternalIP()` appears twice total across the file (Task 1's function definition, and this task's call site).

Run: `grep -n "/ping : Check the PC's network status" WoL.ino`
Expected: one match, immediately followed (next non-blank line) by the new `/extip` help line — confirms placement between `/ping` and `/hwtog` in the help text.

---

### Task 3: Full read-through and handoff for manual multi-board testing

**Files:**
- Read only: `WoL.ino`

No code changes in this task — a consolidated self-check before handing the sketch to the user for real hardware testing, since there is no compiler available in this environment.

- [ ] **Step 1: Read the full `WoL.ino` top-to-bottom**

Confirm:
- `getExternalIP()` is defined once, using a plain `WiFiClient` (not `WiFiClientSecure`), with no board-conditional (`#if defined(...)`) branching inside it.
- The commented-out dead code block that used to exist at the end of the file is gone.
- `handleNewMessage` has an `/extip` branch that sends "Checking external IP...." then `getExternalIP()`'s result, positioned after the `/ping` branch.
- The `/start` welcome text lists `/extip` between `/ping` and `/hwtog`.
- Nothing else in the file changed — `/ping`, Wake-on-LAN, GPIO/relay logic, watchdog handling, and the Telegram bot's TLS setup are untouched.

- [ ] **Step 2: Grep sweep for correctness**

```
grep -c "getExternalIP" WoL.ino
```
Expected: `2` (one function definition, one call site).

```
grep -n "WiFiClientSecure\b" WoL.ino
```
Expected: matches only the existing global `secured_client` declaration and its type usage — no new `WiFiClientSecure` reference was introduced by this feature (it uses plain `WiFiClient`).

```
grep -n "setInsecure" WoL.ino
```
Expected: no matches — the dead code's `setInsecure()` call is gone, and this feature doesn't use TLS at all.

- [ ] **Step 3: Hand off for manual hardware verification — do not attempt this yourself**

Report to the user that the code changes are complete, and ask them to:

1. Compile and flash ESP8266 and the ESP32-C3 Super Mini (plain ESP32 remains optional per existing project status). No new library is required for this feature.
2. Send `/extip` and confirm the reported IP matches the network's actual external IP (checkable independently via a browser on the same network, e.g. searching "what is my ip").
3. Confirm the two-message reply pattern ("Checking external IP...." then the result) matches `/ping`'s existing UX.
4. Confirm `/start` now lists `/extip` in its help text, between `/ping` and `/hwtog`.
5. Optionally, if practical, test the failure path (e.g., temporarily blocking outbound port 80 or disconnecting WAN while keeping local WiFi up) to confirm a friendly error message appears rather than a hang or crash — this is best-effort since it requires deliberately breaking network access.
6. Report back compiler errors verbatim if any board fails to build, and Serial/Telegram output verbatim if the command misbehaves.

Do not mark this task done until the user confirms testing results.

---

## Self-Review Notes

- **Spec coverage:** plain-HTTP transport decision (Task 1), `getExternalIP()` implementation with bounded timeouts and watchdog feeding (Task 1), dead-code cleanup (Task 1, same location), `/extip` command handler and two-message reply pattern (Task 2), `/start` help text update (Task 2), manual multi-board test handoff (Task 3) — every spec section has a task.
- **Placeholder scan:** no TBD/TODO; every code block is complete and copy-pasteable.
- **Type/identifier consistency:** `getExternalIP()` returns `String` in Task 1 and is called as `bot.sendMessage(msg, getExternalIP())` in Task 2, matching `bot.sendMessage`'s existing `(const TBMessage&, const String&)` overload (already used identically for `pingPc()`, which also returns `String`). No naming mismatches.
