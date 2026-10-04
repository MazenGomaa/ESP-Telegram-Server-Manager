#pragma once

#include <stdint.h>

// Non-secret, per-board configuration: pin assignments and timing constants.
//
// ESP32-C3's GPIO2 is a boot-strapping pin, so it can't reuse the ESP8266
// pinout as-is. Pin roles below are chosen to avoid strapping/input-only
// pins on each board; physical wiring must match this table per board:
//
//   Role   | ESP8266 | ESP32 | ESP32-C3
//   -------|---------|-------|----------
//   ledPin |    2    |   2   |    8
//   HWpin  |    5    |   5   |    4
//   PWpin  |    4    |  18   |    5

#if defined(ESP8266)
  #define ledPin 2
  #define HWpin  5
  #define PWpin  4
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  #define ledPin 8
  #define HWpin  4
  #define PWpin  5
#elif defined(ARDUINO_ARCH_ESP32)
  #define ledPin 2
  #define HWpin  5
  #define PWpin  18
#else
  #error "Unsupported board: define ledPin, HWpin, PWpin for this target in config.h"
#endif

const unsigned long BOT_MTBS = 3000;        // mean time between scan messages
const unsigned long RESET_TIME = 36000000;  // periodic self-restart interval
const unsigned long WDT_BOOT_TIMEOUT_S = 60;    // watchdog timeout while setup() runs (ESP32/C3)
const unsigned long WDT_RUN_TIMEOUT_S = 8;      // watchdog timeout once loop() is running
const unsigned long WIFI_BOOT_TIMEOUT = 30000;  // restart if Wi-Fi hasn't joined this long after boot
const unsigned long OTA_WINDOW_MS = 5UL * 60UL * 1000UL;  // how long /ota keeps the OTA listener active

const uint16_t STUN_LOCAL_PORT = 41234;            // local UDP port for the /extip STUN query
const unsigned long STUN_REPLY_TIMEOUT_MS = 2000;  // wait per STUN server before trying the next

const int MAX_DEVICES = 10;             // max devices storable in the NVS device registry
const int SCAN_BATCH_SIZE = 8;          // ARP requests sent per batch during /scan (lwIP's ARP table is small)
const unsigned long ARP_WAIT_MS = 300;  // wait after sending a batch of ARP requests before reading results
