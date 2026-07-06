# NVS Device Registry Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the hardcoded single-target `MAC_ADDR`/`PC_IP` model with an NVS-persisted, named device registry (scan the network, add devices by IP or MAC, select which one `/wol`/`/ping` target) — ESP32/ESP32-C3 only.

**Architecture:** Three new ESP32-only modules — `devices` (NVS storage via `Preferences`), `arp` (MAC↔IP resolution via lwIP's `etharp_request`/`etharp_find_addr`, properly locked), `scan` (batched ARP sweep built on `arp`) — plus small, deliberate interface changes to the existing `send_wol`/`ping` modules (they now take their target as a parameter instead of reading a hardcoded constant), and `commands.cpp` wiring five new commands and rewiring `/wol`/`/ping` to be board-conditional (ESP8266 keeps the old hardcoded behavior; ESP32/C3 use the registry).

**Tech Stack:** `Preferences` (ESP32 NVS wrapper, bundled with the core), lwIP `etharp_request`/`etharp_find_addr` (direct calls, not the GPL-licensed `esp32ARP` library — same class of direct-API approach already used for this project's `/ping` ESP-IDF code), `std::function`/lambdas (already used for `ArduinoOTA` callbacks).

## Global Constraints

- **ESP32 and ESP32-C3 only.** Every new module (`devices`, `arp`, `scan`) and every new command branch in `commands.cpp` must be wrapped in `#if defined(ARDUINO_ARCH_ESP32)`. ESP8266 keeps `/wol`/`/ping` exactly as they were (hardcoded `MAC_ADDR`/`PC_IP` from `secrets.h`).
- **Both `etharp_request()` and `etharp_find_addr()` must be wrapped in `LOCK_TCPIP_CORE()`/`UNLOCK_TCPIP_CORE()`.** The reference `esp32ARP` library (read carefully before writing this plan) only locks the request call, not the table-read call — reading `struct eth_addr*`/`ip4_addr_t*` results from the ARP table without holding the lock is a race against the lwIP internal thread. This plan's `arpLookup()` copies the resolved MAC bytes into a local buffer **while still holding the lock**, then unlocks before formatting/returning — a deliberate improvement over the reference implementation, not just a copy of it.
- **NVS keys must stay within the 15-character limit** (a hard ESP-IDF NVS constraint, verified during design). Device data is stored in fixed-width, index-based keys (`dev0_name`, `dev0_ip`, `dev0_mac`, ... `dev9_mac`) rather than embedding the (arbitrary-length) device name into the key itself.
- **`/wol` needs no IP** — Wake-on-LAN is a broadcast magic packet keyed only by MAC, so it is unaffected by IP drift already. Only `/ping` needs an IP, and per the approved design, it always uses whatever IP is currently stored (no automatic re-resolution on failure).
- **Scan batching:** lwIP's ARP table is small (commonly ~10 entries) — `/scan`'s default 50-address range must be swept in small batches (`SCAN_BATCH_SIZE`, 8 addresses per batch: send that batch's requests, wait `ARP_WAIT_MS`, read results, then move to the next batch) to avoid losing entries to table eviction before they're read.
- No automated test harness exists; verification is manual, performed by the user on real hardware (ESP32 + ESP32-C3 Super Mini only for this phase). **Do not attempt to compile this yourself** — no `arduino-cli` in this environment.
- Design reference: `docs/superpowers/specs/2026-07-06-nvs-device-registry-design.md`.

---

### Task 1: Add config constants and create `devices.h` / `devices.cpp`

**Files:**
- Modify: `config.h` (add three new constants)
- Create: `devices.h`
- Create: `devices.cpp`

**Interfaces:**
- Consumes: nothing new.
- Produces: `MAX_DEVICES`, `SCAN_BATCH_SIZE`, `ARP_WAIT_MS` (`config.h`, consumed by this task and Task 3). `bool saveDevice(const String&, const String&, const String&)`, `bool removeDevice(const String&)`, `bool selectDevice(const String&)`, `String getSelectedDeviceName()`, `bool getSelectedDeviceIP(String&)`, `bool getSelectedDeviceMAC(String&)`, `String listDevices()` (`devices.h`) — consumed by Task 6's `commands.cpp`.

- [ ] **Step 1: Add three constants to `config.h`**

Find:
```cpp
const unsigned long BOT_MTBS = 3000;        // mean time between scan messages
const unsigned long RESET_TIME = 36000000;  // periodic self-restart interval
const unsigned long OTA_WINDOW_MS = 5UL * 60UL * 1000UL;  // how long /ota keeps the OTA listener active
```

Replace with:
```cpp
const unsigned long BOT_MTBS = 3000;        // mean time between scan messages
const unsigned long RESET_TIME = 36000000;  // periodic self-restart interval
const unsigned long OTA_WINDOW_MS = 5UL * 60UL * 1000UL;  // how long /ota keeps the OTA listener active

const int MAX_DEVICES = 10;             // max devices storable in the NVS device registry
const int SCAN_BATCH_SIZE = 8;          // ARP requests sent per batch during /scan (lwIP's ARP table is small)
const unsigned long ARP_WAIT_MS = 300;  // wait after sending a batch of ARP requests before reading results
```

- [ ] **Step 2: Create `devices.h`**

```cpp
#pragma once

#include <Arduino.h>

bool saveDevice(const String &name, const String &ip, const String &mac);
bool removeDevice(const String &name);
bool selectDevice(const String &name);
String getSelectedDeviceName();
bool getSelectedDeviceIP(String &ipOut);
bool getSelectedDeviceMAC(String &macOut);
String listDevices();
```

- [ ] **Step 3: Create `devices.cpp`**

```cpp
#if defined(ARDUINO_ARCH_ESP32)

#include <Preferences.h>

#include "devices.h"
#include "config.h"

static Preferences prefs;

bool saveDevice(const String &name, const String &ip, const String &mac) {
  prefs.begin("devices", false);
  int count = prefs.getInt("count", 0);

  int existingSlot = -1;
  for (int i = 0; i < count; i++) {
    String key = "dev" + String(i) + "_name";
    if (prefs.getString(key.c_str(), "") == name) {
      existingSlot = i;
      break;
    }
  }

  int slot;
  if (existingSlot >= 0) {
    slot = existingSlot;
  } else {
    if (count >= MAX_DEVICES) {
      prefs.end();
      return false;
    }
    slot = count;
    count++;
    prefs.putInt("count", count);
  }

  prefs.putString(("dev" + String(slot) + "_name").c_str(), name);
  prefs.putString(("dev" + String(slot) + "_ip").c_str(), ip);
  prefs.putString(("dev" + String(slot) + "_mac").c_str(), mac);

  prefs.end();
  return true;
}

bool removeDevice(const String &name) {
  prefs.begin("devices", false);
  int count = prefs.getInt("count", 0);

  int slot = -1;
  for (int i = 0; i < count; i++) {
    String key = "dev" + String(i) + "_name";
    if (prefs.getString(key.c_str(), "") == name) {
      slot = i;
      break;
    }
  }

  if (slot < 0) {
    prefs.end();
    return false;
  }

  for (int i = slot; i < count - 1; i++) {
    String nextName = prefs.getString(("dev" + String(i + 1) + "_name").c_str(), "");
    String nextIp = prefs.getString(("dev" + String(i + 1) + "_ip").c_str(), "");
    String nextMac = prefs.getString(("dev" + String(i + 1) + "_mac").c_str(), "");
    prefs.putString(("dev" + String(i) + "_name").c_str(), nextName);
    prefs.putString(("dev" + String(i) + "_ip").c_str(), nextIp);
    prefs.putString(("dev" + String(i) + "_mac").c_str(), nextMac);
  }

  int lastSlot = count - 1;
  prefs.remove(("dev" + String(lastSlot) + "_name").c_str());
  prefs.remove(("dev" + String(lastSlot) + "_ip").c_str());
  prefs.remove(("dev" + String(lastSlot) + "_mac").c_str());

  prefs.putInt("count", count - 1);

  String selected = prefs.getString("selected", "");
  if (selected == name) {
    prefs.putString("selected", "");
  }

  prefs.end();
  return true;
}

bool selectDevice(const String &name) {
  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  bool exists = false;
  for (int i = 0; i < count; i++) {
    if (prefs.getString(("dev" + String(i) + "_name").c_str(), "") == name) {
      exists = true;
      break;
    }
  }
  prefs.end();

  if (!exists) return false;

  prefs.begin("devices", false);
  prefs.putString("selected", name);
  prefs.end();
  return true;
}

String getSelectedDeviceName() {
  prefs.begin("devices", true);
  String selected = prefs.getString("selected", "");
  prefs.end();
  return selected;
}

bool getSelectedDeviceIP(String &ipOut) {
  String name = getSelectedDeviceName();
  if (name == "") return false;

  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  bool found = false;
  for (int i = 0; i < count; i++) {
    if (prefs.getString(("dev" + String(i) + "_name").c_str(), "") == name) {
      ipOut = prefs.getString(("dev" + String(i) + "_ip").c_str(), "");
      found = true;
      break;
    }
  }
  prefs.end();
  return found;
}

bool getSelectedDeviceMAC(String &macOut) {
  String name = getSelectedDeviceName();
  if (name == "") return false;

  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  bool found = false;
  for (int i = 0; i < count; i++) {
    if (prefs.getString(("dev" + String(i) + "_name").c_str(), "") == name) {
      macOut = prefs.getString(("dev" + String(i) + "_mac").c_str(), "");
      found = true;
      break;
    }
  }
  prefs.end();
  return found;
}

String listDevices() {
  prefs.begin("devices", true);
  int count = prefs.getInt("count", 0);
  String selected = prefs.getString("selected", "");

  if (count == 0) {
    prefs.end();
    return "No saved devices.";
  }

  String result = "";
  for (int i = 0; i < count; i++) {
    String name = prefs.getString(("dev" + String(i) + "_name").c_str(), "");
    String ip = prefs.getString(("dev" + String(i) + "_ip").c_str(), "");
    String mac = prefs.getString(("dev" + String(i) + "_mac").c_str(), "");
    result += name;
    if (name == selected) result += " (selected)";
    result += ": " + ip + " / " + mac + "\n";
  }
  prefs.end();
  return result;
}

#endif
```

- [ ] **Step 4: Verify**

Run: `grep -n "MAX_DEVICES\|SCAN_BATCH_SIZE\|ARP_WAIT_MS" config.h`
Expected: all three constants present.

Run: `grep -c "prefs.begin(\"devices\"" devices.cpp`
Expected: `8` (one per public function: `saveDevice`, `removeDevice`×1 for lookup +1 implicitly reused — count exactly: `saveDevice` 1, `removeDevice` 1, `selectDevice` 2 (read-only check, then write), `getSelectedDeviceName` 1, `getSelectedDeviceIP` 1, `getSelectedDeviceMAC` 1, `listDevices` 1 = 8 total).

Run: `grep -n "#if defined(ARDUINO_ARCH_ESP32)" devices.cpp`
Expected: one match, wrapping the entire file's content (paired with a closing `#endif` at the end of the file).

---

### Task 2: Create `arp.h` / `arp.cpp`

**Files:**
- Create: `arp.h`
- Create: `arp.cpp`

**Interfaces:**
- Consumes: nothing new.
- Produces: `bool setupArp()`, `void arpSendRequest(const IPAddress&)`, `bool arpLookup(const IPAddress&, String&)` — `setupArp()` is consumed by Task 7's `WoL.ino`; `arpSendRequest`/`arpLookup` are consumed by Task 3's `scan.cpp` and Task 6's `commands.cpp` (the `/add <name> <ip>` path).

**This is the highest-risk file in the whole project so far** — read the Global Constraints note on locking again before implementing. `etharp_request()` (a state-modifying call) and `etharp_find_addr()` (a table-read call) must **both** be wrapped in `LOCK_TCPIP_CORE()`/`UNLOCK_TCPIP_CORE()` (from `lwip/tcpip.h`). Critically, `arpLookup()` must copy the resolved MAC bytes into a local `uint8_t[6]` buffer **before** calling `UNLOCK_TCPIP_CORE()` — the pointers `etharp_find_addr()` returns point directly into lwIP's internal ARP table, so reading through them after unlocking would race against the lwIP thread potentially mutating that same table entry.

- [ ] **Step 1: Create `arp.h`**

```cpp
#pragma once

#include <Arduino.h>
#include <IPAddress.h>

bool setupArp();
void arpSendRequest(const IPAddress &ip);
bool arpLookup(const IPAddress &ip, String &macOut);
```

- [ ] **Step 2: Create `arp.cpp`**

```cpp
#if defined(ARDUINO_ARCH_ESP32)

#include <WiFi.h>
#include <string.h>
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "lwip/tcpip.h"
#include "lwip/etharp.h"

#include "arp.h"

static struct netif *arpNetif = nullptr;

bool setupArp() {
  esp_netif_t *espNetif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (espNetif == nullptr) {
    return false;
  }
  arpNetif = (struct netif *)esp_netif_get_netif_impl(espNetif);
  return arpNetif != nullptr;
}

void arpSendRequest(const IPAddress &ip) {
  if (arpNetif == nullptr) return;

  ip4_addr_t targetIp;
  targetIp.addr = (uint32_t)ip;

  LOCK_TCPIP_CORE();
  etharp_request(arpNetif, &targetIp);
  UNLOCK_TCPIP_CORE();
}

bool arpLookup(const IPAddress &ip, String &macOut) {
  if (arpNetif == nullptr) return false;

  ip4_addr_t targetIp;
  targetIp.addr = (uint32_t)ip;

  const ip4_addr_t *ipaddrRet;
  struct eth_addr *ethRet;
  uint8_t macBytes[6];
  bool found = false;

  LOCK_TCPIP_CORE();
  int findStatus = etharp_find_addr(arpNetif, &targetIp, &ethRet, &ipaddrRet);
  if (findStatus >= 0) {
    memcpy(macBytes, ethRet->addr, 6);
    found = true;
  }
  UNLOCK_TCPIP_CORE();

  if (!found) {
    return false;
  }

  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
           macBytes[0], macBytes[1], macBytes[2],
           macBytes[3], macBytes[4], macBytes[5]);
  macOut = String(buf);
  return true;
}

#endif
```

- [ ] **Step 3: Verify**

Run: `grep -c "LOCK_TCPIP_CORE()" arp.cpp`
Expected: `2` (one in `arpSendRequest`, one in `arpLookup`).

Run: `grep -n "memcpy(macBytes" arp.cpp`
Expected: one match, positioned between `LOCK_TCPIP_CORE()` and `UNLOCK_TCPIP_CORE()` in `arpLookup` — confirm by reading the function that the `memcpy` line number falls strictly between those two calls' line numbers.

Run: `grep -n "esp_netif_get_handle_from_ifkey\|esp_netif_get_netif_impl" arp.cpp`
Expected: both present, in `setupArp()`.

---

### Task 3: Create `scan.h` / `scan.cpp`

**Files:**
- Create: `scan.h`
- Create: `scan.cpp`

**Interfaces:**
- Consumes: `arpSendRequest`, `arpLookup` (Task 2's `arp.h`), `feedWatchdog()` (`watchdog.h`), `SCAN_BATCH_SIZE`, `ARP_WAIT_MS` (Task 1's `config.h`).
- Produces: `String scanNetwork(int startOctet, int endOctet)`, `bool findIPByMAC(const String&, String&)` — both consumed by Task 6's `commands.cpp`.

Both public functions share the same batched-sweep logic via a private `batchedArpScan()` helper (a `std::function` callback per found device — DRY, avoids duplicating the batching loop between `/scan` and the by-MAC lookup used by `/add`).

- [ ] **Step 1: Create `scan.h`**

```cpp
#pragma once

#include <Arduino.h>

String scanNetwork(int startOctet, int endOctet);
bool findIPByMAC(const String &targetMac, String &ipOut);
```

- [ ] **Step 2: Create `scan.cpp`**

```cpp
#if defined(ARDUINO_ARCH_ESP32)

#include <WiFi.h>
#include <functional>

#include "scan.h"
#include "arp.h"
#include "watchdog.h"
#include "config.h"

static void batchedArpScan(int startOctet, int endOctet, std::function<void(const IPAddress&, const String&)> onFound) {
  IPAddress myIP = WiFi.localIP();

  for (int batchStart = startOctet; batchStart <= endOctet; batchStart += SCAN_BATCH_SIZE) {
    int batchEnd = min(batchStart + SCAN_BATCH_SIZE - 1, endOctet);

    for (int octet = batchStart; octet <= batchEnd; octet++) {
      IPAddress targetIP(myIP[0], myIP[1], myIP[2], octet);
      arpSendRequest(targetIP);
      feedWatchdog();
    }

    delay(ARP_WAIT_MS);
    feedWatchdog();

    for (int octet = batchStart; octet <= batchEnd; octet++) {
      IPAddress targetIP(myIP[0], myIP[1], myIP[2], octet);
      String mac;
      if (arpLookup(targetIP, mac)) {
        onFound(targetIP, mac);
      }
      feedWatchdog();
    }
  }
}

String scanNetwork(int startOctet, int endOctet) {
  String result = "";
  int foundCount = 0;

  batchedArpScan(startOctet, endOctet, [&](const IPAddress &ip, const String &mac) {
    result += ip.toString() + " -> " + mac + "\n";
    foundCount++;
  });

  if (foundCount == 0) {
    return "No devices found.";
  }
  return result;
}

bool findIPByMAC(const String &targetMac, String &ipOut) {
  String upperTarget = targetMac;
  upperTarget.toUpperCase();
  bool found = false;

  batchedArpScan(1, 50, [&](const IPAddress &ip, const String &mac) {
    if (found) return;
    String upperMac = mac;
    upperMac.toUpperCase();
    if (upperMac == upperTarget) {
      ipOut = ip.toString();
      found = true;
    }
  });

  return found;
}

#endif
```

- [ ] **Step 3: Verify**

Run: `grep -n "batchedArpScan" scan.cpp`
Expected: 3 matches (the static function definition, and one call site each in `scanNetwork`/`findIPByMAC`).

Run: `grep -n "SCAN_BATCH_SIZE\|ARP_WAIT_MS" scan.cpp`
Expected: both present, inside `batchedArpScan`.

---

### Task 4: Modify `send_wol.h` / `send_wol.cpp` to take the MAC as a parameter

**Files:**
- Modify: `send_wol.h`
- Modify: `send_wol.cpp`

**Interfaces:**
- Consumes: `WOL` (`globals.h`), `ledPin` (`config.h`) — unchanged.
- Produces: `void sendWOL(const char* mac)` (was `void sendWOL()`) — this new signature is consumed by Task 6's `commands.cpp`, which passes `MAC_ADDR` on ESP8266 or the selected device's MAC on ESP32/C3.

This makes `sendWOL()` itself board-agnostic — it no longer reads `secrets.h`'s `MAC_ADDR` internally at all, so `secrets.h` is dropped from this file's includes. The caller now decides which MAC to send to.

- [ ] **Step 1: Replace `send_wol.h`'s prototype**

Find:
```cpp
#pragma once

void sendWOL();
```

Replace with:
```cpp
#pragma once

void sendWOL(const char* mac);
```

- [ ] **Step 2: Replace `send_wol.cpp`'s body**

Find:
```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <WakeOnLan.h>

#include "send_wol.h"
#include "globals.h"
#include "secrets.h"
#include "config.h"

void sendWOL() {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(MAC_ADDR); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}
```

Replace with:
```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <WakeOnLan.h>

#include "send_wol.h"
#include "globals.h"
#include "config.h"

void sendWOL(const char* mac) {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(mac); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "sendWOL" send_wol.h send_wol.cpp`
Expected: `void sendWOL(const char* mac);` in the header, `void sendWOL(const char* mac) {` in the source — both take the parameter, neither references `MAC_ADDR` or `secrets.h` anymore.

Run: `grep -n "secrets.h\|MAC_ADDR" send_wol.cpp`
Expected: no matches.

---

### Task 5: Modify `ping.h` / `ping.cpp` to take the target IP as a parameter

**Files:**
- Modify: `ping.h`
- Modify: `ping.cpp`

**Interfaces:**
- Consumes: `feedWatchdog()` (`watchdog.h`) — unchanged.
- Produces: `const String pingPc(IPAddress targetIp)` (was `const String pingPc()`) — consumed by Task 6's `commands.cpp`, which passes `PC_IP` on ESP8266 or the selected device's IP (parsed from its stored string) on ESP32/C3.

Same pattern as Task 4: `pingPc()` becomes fully IP-agnostic and no longer includes `secrets.h`. Every `PC_IP` reference inside becomes `targetIp`. The ESP8266/ESP32 board-conditional *implementation* (ESPping vs. ESP-IDF `ping_sock`) is otherwise unchanged.

- [ ] **Step 1: Replace `ping.h`'s prototype**

Find:
```cpp
#pragma once

#include <Arduino.h>

const String pingPc();
```

Replace with:
```cpp
#pragma once

#include <Arduino.h>
#include <IPAddress.h>

const String pingPc(IPAddress targetIp);
```

- [ ] **Step 2: Replace `ping.cpp`'s body**

Find:
```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESPping.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
  #include "ping/ping_sock.h"
  #include "lwip/ip_addr.h"
  #include "lwip/ip4_addr.h"
#endif

#include "ping.h"
#include "watchdog.h"
#include "secrets.h"

#if defined(ARDUINO_ARCH_ESP32)
static volatile bool pingSessionDone = false;
static volatile uint32_t pingReplyCount = 0;

static void onPingSuccess(esp_ping_handle_t hdl, void *args) {
  pingReplyCount = pingReplyCount + 1;
}

static void onPingEnd(esp_ping_handle_t hdl, void *args) {
  pingSessionDone = true;
}
#endif

const String pingPc() {
#if defined(ESP8266)
    bool ret = Ping.ping(PC_IP);
#elif defined(ARDUINO_ARCH_ESP32)
    pingReplyCount = 0;
    pingSessionDone = false;

    ip_addr_t target_addr;
    IP_ADDR4(&target_addr, PC_IP[0], PC_IP[1], PC_IP[2], PC_IP[3]);

    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    config.target_addr = target_addr;
    config.count = 5;

    esp_ping_callbacks_t cbs = {
      .cb_args = nullptr,
      .on_ping_success = onPingSuccess,
      .on_ping_timeout = nullptr,
      .on_ping_end = onPingEnd
    };

    esp_ping_handle_t ping;
    esp_ping_new_session(&config, &cbs, &ping);
    esp_ping_start(ping);

    unsigned long pingStart = millis();
    while (!pingSessionDone && millis() - pingStart < 10000) {
      feedWatchdog();
      delay(50);
    }

    esp_ping_stop(ping);
    esp_ping_delete_session(ping);

    bool ret = pingReplyCount > 0;
#endif
    String message = "PC is ";
    if (ret) {
      message += "connected";
    } else {
      message += "not connected";
    }
    return message;
}
```

Replace with:
```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESPping.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
  #include "ping/ping_sock.h"
  #include "lwip/ip_addr.h"
  #include "lwip/ip4_addr.h"
#endif

#include "ping.h"
#include "watchdog.h"

#if defined(ARDUINO_ARCH_ESP32)
static volatile bool pingSessionDone = false;
static volatile uint32_t pingReplyCount = 0;

static void onPingSuccess(esp_ping_handle_t hdl, void *args) {
  pingReplyCount = pingReplyCount + 1;
}

static void onPingEnd(esp_ping_handle_t hdl, void *args) {
  pingSessionDone = true;
}
#endif

const String pingPc(IPAddress targetIp) {
#if defined(ESP8266)
    bool ret = Ping.ping(targetIp);
#elif defined(ARDUINO_ARCH_ESP32)
    pingReplyCount = 0;
    pingSessionDone = false;

    ip_addr_t target_addr;
    IP_ADDR4(&target_addr, targetIp[0], targetIp[1], targetIp[2], targetIp[3]);

    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    config.target_addr = target_addr;
    config.count = 5;

    esp_ping_callbacks_t cbs = {
      .cb_args = nullptr,
      .on_ping_success = onPingSuccess,
      .on_ping_timeout = nullptr,
      .on_ping_end = onPingEnd
    };

    esp_ping_handle_t ping;
    esp_ping_new_session(&config, &cbs, &ping);
    esp_ping_start(ping);

    unsigned long pingStart = millis();
    while (!pingSessionDone && millis() - pingStart < 10000) {
      feedWatchdog();
      delay(50);
    }

    esp_ping_stop(ping);
    esp_ping_delete_session(ping);

    bool ret = pingReplyCount > 0;
#endif
    String message = "PC is ";
    if (ret) {
      message += "connected";
    } else {
      message += "not connected";
    }
    return message;
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "pingPc" ping.h ping.cpp`
Expected: `const String pingPc(IPAddress targetIp);` in the header, `const String pingPc(IPAddress targetIp) {` in the source.

Run: `grep -n "secrets.h\|PC_IP" ping.cpp`
Expected: no matches (only `targetIp` is used now).

---

### Task 6: Wire up the new commands in `commands.cpp`

**Files:**
- Modify: `commands.cpp` (replace the entire file)

**Interfaces:**
- Consumes: `sendWOL(const char*)` (Task 4), `pingPc(IPAddress)` (Task 5), `saveDevice`/`removeDevice`/`selectDevice`/`getSelectedDeviceName`/`getSelectedDeviceIP`/`getSelectedDeviceMAC`/`listDevices` (Task 1's `devices.h`), `arpSendRequest`/`arpLookup` (Task 2's `arp.h`), `scanNetwork`/`findIPByMAC` (Task 3's `scan.h`), `bot` (`telegram_bot.h`), `MAC_ADDR`/`PC_IP`/`MY_ID` (`secrets.h`), `ledPin`/`HWpin`/`PWpin` (`config.h`).
- Produces: nothing new consumed by later tasks — this is the last functional integration point (Task 7 only adds one `setupArp()` call to `WoL.ino`).

`/wol` and `/ping` become board-conditional: ESP8266 keeps calling `sendWOL(MAC_ADDR)`/`pingPc(PC_IP)` exactly as before; ESP32/C3 pull the target from the device registry, replying with "No device selected. Use /select <name> first." if nothing is selected yet. Five new commands (`/scan`, `/add`, `/devices`, `/remove`, `/select`) are ESP32/C3-only, each wrapped in `#if defined(ARDUINO_ARCH_ESP32)`.

- [ ] **Step 1: Replace the entire contents of `commands.cpp`**

```cpp
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include "commands.h"
#include "telegram_bot.h"
#include "send_wol.h"
#include "ping.h"
#include "external_ip.h"
#include "uptime.h"
#include "ota.h"
#include "secrets.h"
#include "config.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "devices.h"
#include "arp.h"
#include "scan.h"
#endif

void handleNewMessage(TBMessage &msg) {

  Serial.print("handleNewMessage from ");
  Serial.println((long)msg.sender.id);

  if (msg.sender.id != MY_ID) return;

  String text = msg.text;

  String from_name = msg.sender.firstName;
  if (from_name == "") from_name = "Guest";

  if (text == "/wol") {
#if defined(ESP8266)
    sendWOL(MAC_ADDR);
    bot.sendMessage(msg, "WoL Packet sent!");
#elif defined(ARDUINO_ARCH_ESP32)
    String mac;
    if (!getSelectedDeviceMAC(mac)) {
      bot.sendMessage(msg, "No device selected. Use /select <name> first.");
    } else {
      sendWOL(mac.c_str());
      bot.sendMessage(msg, "WoL Packet sent!");
    }
#endif
  }
  else if (text == "/alive") {
    bot.sendMessage(msg, "yuuup!");
  }
  else if (text == "/ping") {
    bot.sendMessage(msg, "Pinging PC....");
#if defined(ESP8266)
    bot.sendMessage(msg, pingPc(PC_IP));
#elif defined(ARDUINO_ARCH_ESP32)
    String ipStr;
    if (!getSelectedDeviceIP(ipStr)) {
      bot.sendMessage(msg, "No device selected. Use /select <name> first.");
    } else {
      IPAddress ip;
      ip.fromString(ipStr);
      bot.sendMessage(msg, pingPc(ip));
    }
#endif
  }
  else if (text == "/extip") {
    bot.sendMessage(msg, "Checking external IP....");
    bot.sendMessage(msg, getExternalIP());
  }
  else if (text == "/uptime") {
    bot.sendMessage(msg, formatUptime());
  }
  else if (text == "/ledon") {
    digitalWrite(ledPin, LOW); // turn the LED on
    bot.sendMessage(msg, "Led is ON");
  }
  else if (text == "/ledoff") {
    digitalWrite(ledPin, HIGH); // turn the LED off
    bot.sendMessage(msg, "Led is OFF");
  }
  else if (text == "/ota") {
    triggerOTA();
    bot.sendMessage(msg, "OTA update mode enabled for 5 minutes. Device IP: " + WiFi.localIP().toString());
  }
#if defined(ARDUINO_ARCH_ESP32)
  else if (text == "/scan" || text.startsWith("/scan ")) {
    int startOctet = 1;
    int endOctet = 50;
    if (text.length() > 6) {
      String args = text.substring(6);
      args.trim();
      int spaceIdx = args.indexOf(' ');
      if (spaceIdx > 0) {
        startOctet = args.substring(0, spaceIdx).toInt();
        endOctet = args.substring(spaceIdx + 1).toInt();
      }
    }
    bot.sendMessage(msg, "Scanning " + String(startOctet) + "-" + String(endOctet) + "...");
    bot.sendMessage(msg, scanNetwork(startOctet, endOctet));
  }
  else if (text.startsWith("/add ")) {
    String args = text.substring(5);
    args.trim();
    int spaceIdx = args.indexOf(' ');
    if (spaceIdx < 0) {
      bot.sendMessage(msg, "Usage: /add <name> <ip-or-mac>");
    } else {
      String name = args.substring(0, spaceIdx);
      String target = args.substring(spaceIdx + 1);
      target.trim();

      if (target.indexOf(':') >= 0) {
        bot.sendMessage(msg, "Scanning for device with MAC " + target + "...");
        String foundIp;
        if (findIPByMAC(target, foundIp)) {
          saveDevice(name, foundIp, target);
          bot.sendMessage(msg, "Added " + name + ": " + foundIp + " / " + target);
        } else {
          bot.sendMessage(msg, "Could not find a device with that MAC address.");
        }
      } else if (target.indexOf('.') >= 0) {
        IPAddress ip;
        if (!ip.fromString(target)) {
          bot.sendMessage(msg, "Invalid IP address.");
        } else {
          arpSendRequest(ip);
          delay(300);
          feedWatchdog();
          String mac;
          if (arpLookup(ip, mac)) {
            saveDevice(name, target, mac);
            bot.sendMessage(msg, "Added " + name + ": " + target + " / " + mac);
          } else {
            bot.sendMessage(msg, "Could not resolve MAC address for that IP.");
          }
        }
      } else {
        bot.sendMessage(msg, "Usage: /add <name> <ip-or-mac>");
      }
    }
  }
  else if (text == "/devices") {
    bot.sendMessage(msg, listDevices());
  }
  else if (text.startsWith("/remove ")) {
    String name = text.substring(8);
    name.trim();
    if (removeDevice(name)) {
      bot.sendMessage(msg, "Removed device: " + name);
    } else {
      bot.sendMessage(msg, "No saved device named '" + name + "'.");
    }
  }
  else if (text.startsWith("/select ")) {
    String name = text.substring(8);
    name.trim();
    if (selectDevice(name)) {
      bot.sendMessage(msg, "Selected device: " + name);
    } else {
      bot.sendMessage(msg, "No saved device named '" + name + "'.");
    }
  }
#endif
  else if (text == "/hwtog") {

    if (digitalRead(PWpin)) {
      bot.sendMessage(msg, "Powering On the PC thrugh HW...");
    } else {
      bot.sendMessage(msg, "Powering Off the PC thrugh HW...");
    }

    delay(500);
    digitalWrite(HWpin, LOW);
    delay(500);
    digitalWrite(HWpin, HIGH);

    delay(3000);

    if (!digitalRead(PWpin)) {
      bot.sendMessage(msg, "PC is now Powerd on");
    } else {
      bot.sendMessage(msg, "PC is now Powerd off");
    }
  }
  else if (text == "/pwstat") {
    if (!digitalRead(PWpin)) {
      bot.sendMessage(msg, "The PC is Powerd on");
    } else {
      bot.sendMessage(msg, "The PC is Powerd off");
    }
  }
  else if (text == "/start") {
    String welcome = "Welcome to <b>PCman Bot</b>, " + from_name + ".\n";
    welcome += "This bot lets you remotely control your computer through an ESP.\n\n";
    welcome += "<b>Power control</b>\n";
    welcome += "/wol - Send a Wake-on-LAN packet\n";
    welcome += "/hwtog - Toggle the PC's physical power switch\n";
    welcome += "/pwstat - Check the PC's power status\n\n";
    welcome += "<b>Diagnostics</b>\n";
    welcome += "/ping - Check the PC's network status\n";
    welcome += "/extip - Check the ESP's external IP\n";
    welcome += "/uptime - Check how long the bot has been running\n";
    welcome += "/alive - Check the bot status\n\n";
#if defined(ARDUINO_ARCH_ESP32)
    welcome += "<b>Device registry</b>\n";
    welcome += "/scan [start] [end] - Scan the network for devices (default 1-50)\n";
    welcome += "/add <name> <ip-or-mac> - Save a device by IP or MAC\n";
    welcome += "/devices - List saved devices\n";
    welcome += "/remove <name> - Delete a saved device\n";
    welcome += "/select <name> - Choose which device /wol and /ping target\n\n";
#endif
    welcome += "<b>ESP controls</b>\n";
    welcome += "/ledon / /ledoff - Toggle the onboard LED\n";
    welcome += "/ota - Enable OTA firmware update mode for 5 minutes\n";

    bot.sendMessage(msg, welcome);
  }
}
```

- [ ] **Step 2: Verify**

Run: `grep -n "sendWOL(MAC_ADDR)\|sendWOL(mac.c_str())" commands.cpp`
Expected: both present — the ESP8266 branch passes the secret constant, the ESP32/C3 branch passes the registry lookup result.

Run: `grep -n "pingPc(PC_IP)\|pingPc(ip)" commands.cpp`
Expected: both present, same board split.

Run: `grep -cE "\"/scan|\"/add |\"/devices\"|\"/remove |\"/select " commands.cpp`
Expected: at least 5 matches (one per new command: `/scan`, `/add`, `/devices`, `/remove`, `/select`).

Run: `grep -n "#if defined(ARDUINO_ARCH_ESP32)" commands.cpp`
Expected: 3 matches — the include block near the top, the block wrapping the five new command branches, and the block wrapping the `/start` help text's new "Device registry" section.

---

### Task 7: Call `setupArp()` from `WoL.ino`

**Files:**
- Modify: `WoL.ino`

**Interfaces:**
- Consumes: `setupArp()` (Task 2's `arp.h`).
- Produces: nothing new.

- [ ] **Step 1: Add the conditional `arp.h` include**

Find:
```cpp
#include "secrets.h"
#include "config.h"
#include "globals.h"
#include "watchdog.h"
#include "telegram_bot.h"
#include "ota.h"
#include "commands.h"
```

Replace with:
```cpp
#include "secrets.h"
#include "config.h"
#include "globals.h"
#include "watchdog.h"
#include "telegram_bot.h"
#include "ota.h"
#include "commands.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "arp.h"
#endif
```

- [ ] **Step 2: Call `setupArp()` in `setup()`, after `setupTelegramBot()`**

Find:
```cpp
  setupOTA();
  setupTelegramBot();

  digitalWrite(ledPin, HIGH); // turn the LED on
  feedWatchdog();  //  watchdog timer feed
}
```

Replace with:
```cpp
  setupOTA();
  setupTelegramBot();

#if defined(ARDUINO_ARCH_ESP32)
  setupArp();
#endif

  digitalWrite(ledPin, HIGH); // turn the LED on
  feedWatchdog();  //  watchdog timer feed
}
```

- [ ] **Step 3: Verify**

Run: `grep -n "setupArp" WoL.ino`
Expected: one match — the `setupArp();` call site inside the `#if defined(ARDUINO_ARCH_ESP32)` block in `setup()`.

Run: `grep -n "arp.h" WoL.ino`
Expected: one match — the `#include "arp.h"` line, itself inside its own `#if defined(ARDUINO_ARCH_ESP32)` block near the top of the file.

---

### Task 8: Full read-through and handoff for manual multi-board testing

**Files:**
- Read only: `WoL.ino`, `config.h`, `devices.h`, `devices.cpp`, `arp.h`, `arp.cpp`, `scan.h`, `scan.cpp`, `send_wol.h`, `send_wol.cpp`, `ping.h`, `ping.cpp`, `commands.cpp`

No code changes in this task — a consolidated cross-file check before handing the sketch to the user, since this phase touches the highest-risk networking code in the project and there is no compiler available in this environment.

- [ ] **Step 1: Confirm the ESP32/C3-only boundary is airtight**

Read `devices.cpp`, `arp.cpp`, `scan.cpp` fully and confirm each file's entire body (not just parts of it) is wrapped in `#if defined(ARDUINO_ARCH_ESP32)` / `#endif` — an unguarded function in any of these three files would fail to link on ESP8266.

Read `commands.cpp` and confirm every reference to `devices.h`/`arp.h`/`scan.h` functions (`saveDevice`, `removeDevice`, `selectDevice`, `getSelectedDeviceName`, `getSelectedDeviceIP`, `getSelectedDeviceMAC`, `listDevices`, `arpSendRequest`, `arpLookup`, `scanNetwork`, `findIPByMAC`) appears only inside an `#if defined(ARDUINO_ARCH_ESP32)` block.

- [ ] **Step 2: Confirm the locking discipline in `arp.cpp`**

Re-read `arpLookup()` specifically: confirm `memcpy(macBytes, ethRet->addr, 6)` happens strictly between `LOCK_TCPIP_CORE()` and `UNLOCK_TCPIP_CORE()`, and that nothing after `UNLOCK_TCPIP_CORE()` dereferences `ethRet` or `ipaddrRet` (only the already-copied `macBytes` local array should be used after unlocking).

- [ ] **Step 3: Confirm `sendWOL`/`pingPc`'s new signatures are used consistently**

```
grep -rn "sendWOL(" *.cpp *.ino
```
Expected: every call site passes an argument (`sendWOL(MAC_ADDR)`, `sendWOL(mac.c_str())`) — no zero-argument `sendWOL()` calls remain anywhere.

```
grep -rn "pingPc(" *.cpp *.ino
```
Expected: every call site passes an argument (`pingPc(PC_IP)`, `pingPc(ip)`) — no zero-argument `pingPc()` calls remain anywhere.

- [ ] **Step 4: Grep sweep for NVS key-length safety**

```
grep -n "\"dev\" + String" devices.cpp
```
Expected: every generated key follows the `dev<N>_name`/`dev<N>_ip`/`dev<N>_mac` pattern (never embeds a user-supplied device name into a key) — confirms the 15-character NVS key limit can't be violated regardless of what name the user picks.

- [ ] **Step 5: Hand off for manual hardware verification — do not attempt this yourself**

Report to the user that the code changes are complete, and ask them to:

1. Compile and flash the ESP32-C3 Super Mini and (if available) a plain ESP32. **ESP8266 should also be re-tested** to confirm `/wol`/`/ping` still work exactly as before, since their internal call signatures changed even though their board-conditional behavior didn't.
2. Run `/scan` with no arguments and confirm it reports real devices on the local network within a reasonable time (expect it to take some seconds, given the batched design).
3. `/add` a device by IP; confirm the resolved MAC is correct (cross-check via the device's own network settings or your router's client list).
4. `/add` a device by MAC; confirm the resolved IP is correct.
5. `/select` a device, then confirm `/wol` and `/ping` act on it correctly.
6. `/devices` and `/remove` behave as expected; reboot the board and confirm saved devices and the selection persist (NVS durability).
7. Confirm `/hwtog`/`/pwstat` are completely unaffected by any of the above.
8. Report back compiler errors verbatim if any board fails to build, and Serial/Telegram output verbatim if any command misbehaves — given how novel the ARP subsystem is, expect this phase to need more back-and-forth than earlier ones.

Do not mark this task done until the user confirms testing results.

---

## Self-Review Notes

- **Spec coverage:** ESP32/C3-only scope (every new file's `#if` guard), NVS storage schema respecting the 15-char key limit (Task 1), ARP resolution with correct locking on both calls (Task 2), batched scan respecting the small ARP table (Task 3), `/wol`'s MAC-only immunity to IP drift and manual-only IP refresh for `/ping` (Tasks 4-6), all 5 new commands plus `/wol`/`/ping` rewiring and `/start` update (Task 6), `arp.h` wiring into `setup()` (Task 7), cross-file safety sweep and hardware handoff (Task 8) — every spec section has a task.
- **Placeholder scan:** no TBD/TODO; every code block is complete and copy-pasteable, including the full NVS schema logic (slot shifting on remove, existing-device update-in-place on re-add) and the full ARP locking pattern.
- **Type/identifier consistency:** `sendWOL(const char* mac)` (Task 4) is called as `sendWOL(MAC_ADDR)` (a `const char*` from `secrets.h`) and `sendWOL(mac.c_str())` (a `String`'s C-string) in Task 6 — both valid. `pingPc(IPAddress targetIp)` (Task 5) is called as `pingPc(PC_IP)` (already an `IPAddress` per `secrets.h`) and `pingPc(ip)` (an `IPAddress` populated via `.fromString()`) in Task 6 — both valid. `devices.h`'s function names/signatures (Task 1) match exactly how Task 6 calls them. `arp.h`'s `arpSendRequest`/`arpLookup` (Task 2) match exactly how Task 3 and Task 6 call them.
