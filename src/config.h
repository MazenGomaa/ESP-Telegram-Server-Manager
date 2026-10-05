#pragma once

#include <stdint.h>

// Non-secret, per-board configuration: pin assignments and timing constants.
//
// ESP32 and ESP32-C3 have five power channels. Channel numbers are fixed; a
// pin the board doesn't have is -1 and that half of the channel is absent.
//
//   Channel | ESP32 relay | ESP32 sense | C3 relay | C3 sense
//   --------|-------------|-------------|----------|---------
//      1    |     23      |     33      |    4     |    20
//      2    |     22      |     25      |    3     |    10
//      3    |     21      |     26      |    1     |    -
//      4    |     19      |     27      |    0     |    -
//      5    |     18      |     14      |    -     |    7
//
// C3: GPIO9, GPIO8 and GPIO21 are deliberately unused for channels (boot
// strapping pins / boot-log pin). GPIO8 remains the status LED.
//
// ESP8266 has a single relay (HWpin) and a single sense line (PWpin).

#if defined(ESP8266)
  #define ledPin 2
  #define HWpin  5
  #define PWpin  4
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  #define ledPin 8
  const int8_t RELAY_PINS[5] = {4, 3, 1, 0, -1};
  const int8_t SENSE_PINS[5] = {20, 10, -1, -1, 7};
#elif defined(ARDUINO_ARCH_ESP32)
  #define ledPin 2
  const int8_t RELAY_PINS[5] = {23, 22, 21, 19, 18};
  const int8_t SENSE_PINS[5] = {33, 25, 26, 27, 14};
#else
  #error "Unsupported board: add its pins to config.h"
#endif

// How each channel is wired (ESP32 / ESP32-C3). This describes the hardware,
// so it is fixed at compile time: edit it for a new board revision and
// reflash. Entries are channels 1 to 5, in order.
//
//   WIRING_SUPPLY  the relay switches the machine's supply. /on and /off set
//                  it and it stays; the state is saved and restored at boot.
//   WIRING_BUTTON  the relay is across the machine's power button. /on and
//                  /off press it only if the sense line shows it is needed.
//
//   ACTIVE_LOW / ACTIVE_HIGH
//                  relay: the GPIO level that energises the relay.
//                  sense: the GPIO level that means "powered on".
//
//   SUPPLY_NC      true if a supply load is on the relay's normally-closed
//                  contact (idle relay = load ON). Ignored for buttons.
#define WIRING_SUPPLY 0
#define WIRING_BUTTON 1
#define ACTIVE_LOW    0
#define ACTIVE_HIGH   1

#if defined(ARDUINO_ARCH_ESP32)
const uint8_t CHANNEL_WIRING[5] = {WIRING_SUPPLY, WIRING_SUPPLY, WIRING_SUPPLY, WIRING_BUTTON, WIRING_BUTTON};
const uint8_t RELAY_ACTIVE[5]   = {ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW};
const uint8_t SENSE_ACTIVE[5]   = {ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW};
const bool    SUPPLY_NC[5]      = {false, false, false, false, false};
#endif

const unsigned long BOT_MTBS = 3000;        // mean time between scan messages
const unsigned long RESET_TIME = 36000000;  // periodic self-restart interval
const unsigned long WDT_BOOT_TIMEOUT_S = 60;    // watchdog timeout while setup() runs (ESP32/C3)
const unsigned long WDT_RUN_TIMEOUT_S = 8;      // watchdog timeout once loop() is running
const unsigned long WIFI_RETRY_MS = 30000;              // at boot, re-issue the Wi-Fi join this often while not connected
const unsigned long WIFI_BOOT_RESTART_MS = 10UL * 60UL * 1000UL;  // last resort: restart the chip after this long with no Wi-Fi at boot
const unsigned long OTA_WINDOW_MS = 5UL * 60UL * 1000UL;  // how long /ota keeps the OTA listener active

const uint16_t STUN_LOCAL_PORT = 41234;            // local UDP port for the /extip STUN query
const unsigned long STUN_REPLY_TIMEOUT_MS = 2000;  // wait per STUN server before trying the next

const int MAX_DEVICES = 10;             // max devices storable in the NVS device registry
// ARP scanning (/scan, /add by MAC). Requests are sent one at a time at a
// steady pace: sent in bursts, most of them never get an answer (measured on
// the owner's network, see docs/platform-notes.md).
const unsigned long ARP_REQUEST_GAP_MS = 150;  // time between two ARP requests
const unsigned long ARP_REPLY_WAIT_MS = 600;   // how long to keep looking for the answer to one request
