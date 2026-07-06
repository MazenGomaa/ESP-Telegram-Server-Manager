# Design: NVS device registry with ARP scan/resolve (Phase 3)

Date: 2026-07-06

## Context

The original hardcoded `PC_IP`/`MAC_ADDR` design breaks when the target PC's DHCP-assigned IP drifts over time — the project's own history shows this: the `/ping` command silently stopped working after some time, which is why a physical GPIO power-sense workaround was added instead of a real fix. Phase 3 replaces the hardcoded single-target model with a named, NVS-persisted device registry: the user scans the network, adds discovered (or manually specified) devices by name, and selects which one `/wol`/`/ping` currently target.

This is Phase 3 of the project's feature roadmap (Phase 1: AsyncTelegram2 migration; Phase 2: `/extip`; a follow-up added OTA/`/uptime`/`/start` formatting; a multi-file refactor prepared the codebase structure for this phase).

## Board scope

**ESP32 and ESP32-C3 only.** Both NVS-backed persistent storage (via Arduino's `Preferences` library) and ARP-table access (via lwIP/`esp_netif` internals) are ESP32-family-specific — ESP8266 runs a different, older lwIP fork without equivalent APIs, and there's no known library or pattern porting this technique to it. Per the user's explicit decision, ESP8266 keeps its current hardcoded `PC_IP`/`MAC_ADDR` behavior unchanged; it does not gain the device registry.

## Storage

A `Preferences` namespace (e.g. `"devices"`) holds:
- An index of saved device names (capped at 10 devices, to keep the NVS footprint small and predictable).
- Per device: its IP address and MAC address, keyed by name.
- The name of the currently "selected" device (used by `/wol` and `/ping`).

## Device targeting

A new `/select <name>` command sets which saved device `/wol` and `/ping` act on, replacing their current hardcoded `MAC_ADDR`/`PC_IP` targets. `/hwtog` and `/pwstat` are **unaffected** — they stay tied to the one physical relay/GPIO wiring, since there's only one physical machine wired to the ESP regardless of how many network devices are registered.

## IP drift handling

Fully manual, per the user's choice: `/ping` always uses whatever IP is currently stored for the selected device. If a device's IP drifts (DHCP lease change), the user re-runs `/add` (or `/scan` then `/add`) to refresh the stored IP. No automatic re-resolution on ping failure — this keeps `/ping`'s timing simple and predictable, at the cost of requiring a manual refresh when drift happens. `/wol` is inherently immune to IP drift already, since Wake-on-LAN magic packets are sent to the broadcast address using only the MAC address — no IP is needed to wake a device.

## Scanning and MAC/IP resolution

**Technique: ARP-based, not ping-based.** Prior art (a small `esp32ARP` Arduino library and a companion ESP32 network-scanner project) confirms ARP scanning is the right approach: broadcast an ARP request for a candidate IP, then read the result from lwIP's ARP table. This is faster per-address than ICMP ping and — importantly — finds devices that don't respond to ping but do answer ARP (most consumer devices/OSes).

**Implementation approach:** rather than depending on the GPL-3.0-licensed `esp32ARP` library, this is implemented directly using lwIP's own `etharp_request()` (send an ARP request) and `etharp_find_addr()` (read a resolved entry from the ARP table) — the same pattern already used for this project's own `/ping` ESP-IDF implementation (`ping/ping_sock.h`, direct low-level API calls rather than a third-party wrapper). The lwIP network interface handle these functions need is obtained via `esp_netif_get_handle_from_ifkey("WIFI_STA_DEF")` (gets the ESP-NETIF handle for the WiFi station interface) followed by `esp_netif_get_netif_impl()` (converts it to the underlying lwIP `struct netif*`).

**Batching constraint:** lwIP's ARP table is small (commonly on the order of 10 entries). Scanning the default 50-address range in one pass would overflow the table before all results could be read back, silently losing early responses. `/scan` therefore works in small batches (roughly 8-10 IPs at a time): send that batch's ARP requests, wait briefly for replies, read and record the table, clear/move on, then start the next batch.

**This is the highest-risk, least-proven part of the whole project.** It's more novel than the ESP32 `/ping` fix from Phase 0 — exact API signatures and behavior will need careful verification during implementation planning (same rigor applied to `ping_sock` previously), and real-hardware testing may surface issues the earlier, better-trodden phases didn't.

**Scan results are ephemeral.** `/scan`'s temporary IP→MAC buffer is shown once in the Telegram reply, then discarded — nothing is persisted to NVS unless the user explicitly runs `/add` afterward, keeping RAM usage bounded regardless of how large a scan range is requested.

**Default scan range:** `.1`-`.50` on the ESP's own subnet, derived automatically from `WiFi.localIP()`/`WiFi.subnetMask()` (the same values already used for Wake-on-LAN broadcast address calculation) — the user doesn't need to type their subnet.

## Commands

- **`/scan [start] [end]`** — scans a range of last-octet values on the ESP's subnet (default `1 50`). Replies with a list of discovered IP+MAC pairs. Nothing is saved automatically.
- **`/add <name> <ip-or-mac>`** — auto-detects whether the second argument is an IP (contains dots) or a MAC (contains colons).
  - By IP: sends one ARP request and resolves the MAC via `etharp_find_addr()`.
  - By MAC: runs an internal scan (same mechanism as `/scan`) across the default range, looking for a discovered device whose MAC matches the one given, recovering its current IP.
  - Saves the resulting name→IP/MAC pair to NVS (subject to the 10-device cap).
- **`/devices`** — lists all saved devices (name, IP, MAC), and indicates which one is currently selected.
- **`/remove <name>`** — deletes a saved device from NVS.
- **`/select <name>`** — sets the active device that `/wol`/`/ping` target.

`/start`'s help text gets a new section listing these commands.

## Testing / verification plan

No automated tests exist for this project (single Arduino sketch, manual hardware verification only). Verification, performed by the user (not this agent — no `arduino-cli` in this environment, and this phase is ESP32/C3-only so testing happens only on those boards, not ESP8266):

1. Compile for ESP32 and the ESP32-C3 Super Mini.
2. Run `/scan` with no arguments and confirm it reports real devices on the local network within a reasonable time.
3. `/add` a device by IP and confirm the resolved MAC is correct (verify independently, e.g. via the device's own network settings or a router's client list).
4. `/add` a device by MAC and confirm the resolved IP is correct.
5. `/select` a device, then confirm `/wol` and `/ping` act on it correctly.
6. `/devices` and `/remove` behave as expected; confirm saved devices persist across a reboot (NVS durability).
7. Confirm `/hwtog`/`/pwstat` are unaffected by any of the above (still control the one physical relay regardless of selection).
8. Given the novelty of the ARP subsystem, expect this phase's implementation to likely need iteration based on real hardware behavior, more so than earlier phases.

## Out of scope

- ESP8266 support for any part of this feature (per board-scope decision above).
- Automatic IP re-resolution on ping failure (per IP-drift-handling decision above).
- Any change to `/hwtog`, `/pwstat`, Wake-on-LAN's underlying mechanism, or any command outside this feature's scope.
- OTA password protection, and any other previously-deferred item from earlier phases — unrelated to this work.
