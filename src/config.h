#pragma once

#include <stdint.h>

// Non-secret, per-board configuration: pin assignments and timing constants.
//
// ESP32 and ESP32-C3 have five power channels, the ESP8266 four. Channel
// numbers are fixed; a pin the board doesn't have is -1 and that half of the
// channel is absent.
//
//   Channel | ESP32 relay | ESP32 sense | C3 relay | C3 sense
//   --------|-------------|-------------|----------|---------
//      1    |     23      |     33      |    4     |    20
//      2    |     22      |     25      |    3     |    10
//      3    |     21      |     26      |    1     |    6
//      4    |     19      |     27      |    0     |    5
//      5    |     18      |     14      |    2     |    7
//
// ESP32-C3 Super Mini: the header brings out GPIO0-10, 20 and 21. Three of
// them constrain what may be connected:
//   GPIO9  strapping pin with the BOOT button: LOW at reset means download
//          mode. Not used.
//   GPIO8  strapping pin and the onboard LED. Kept as the status LED.
//   GPIO21 UART TX: the ROM prints the boot log on it at every reset. Not used.
//   GPIO2  strapping pin that must not be LOW at reset. It is safe as a
//          relay OUTPUT, because an active-low relay input idles HIGH and the
//          pin floats during reset; it must never be a sense input, which a
//          powered machine would pull LOW. It carries relay 5, a button
//          relay, so it is only ever energised for a moment.
// Sense inputs are therefore all on pins with no boot role: 20, 10, 6, 5, 7.
//
// ESP8266 with a 4-relay module: relays on GPIO5, 4, 13, 12. With those four
// taken, GPIO14 is the only pin left that is free at boot and has a pull-up,
// so at most one channel can have a sense line; none is assigned by default.
// The ESP8266 has no internal pull-downs: an active-high sense line there
// needs its own pull-down resistor. It also cannot hold a pin through a
// reset: an energised relay drops for about a second at every restart, then
// comes back from the saved state.

#if defined(ESP8266)
  #define ledPin 2
  const uint8_t CHANNEL_COUNT = 4;
  const int8_t RELAY_PINS[CHANNEL_COUNT] = {5, 4, 13, 12};
  const int8_t SENSE_PINS[CHANNEL_COUNT] = {-1, -1, -1, -1};
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  #define ledPin 8
  const uint8_t CHANNEL_COUNT = 5;
  const int8_t RELAY_PINS[CHANNEL_COUNT] = {4, 3, 1, 0, 2};
  const int8_t SENSE_PINS[CHANNEL_COUNT] = {20, 10, 6, 5, 7};
#elif defined(ARDUINO_ARCH_ESP32)
  #define ledPin 2
  const uint8_t CHANNEL_COUNT = 5;
  const int8_t RELAY_PINS[CHANNEL_COUNT] = {23, 22, 21, 19, 18};
  const int8_t SENSE_PINS[CHANNEL_COUNT] = {33, 25, 26, 27, 14};
#else
  #error "Unsupported board: add its pins to config.h"
#endif

// How each channel is wired. This describes the hardware, so it is fixed at
// compile time: edit it for a new board revision and reflash. Entries are
// channels 1 to CHANNEL_COUNT, in order; each board has its own tables below.
//
//   WIRING_SUPPLY  the relay switches the machine's supply. /on and /off set
//                  it and it stays; the state is saved and restored at boot.
//   WIRING_BUTTON  the relay is across the machine's power button. /on and
//                  /off press it only if the sense line shows it is needed;
//                  without a sense line only /tog and /off -f work.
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

#if defined(ESP8266)
const uint8_t CHANNEL_WIRING[CHANNEL_COUNT] = {WIRING_SUPPLY, WIRING_SUPPLY, WIRING_SUPPLY, WIRING_SUPPLY};
const uint8_t RELAY_ACTIVE[CHANNEL_COUNT]   = {ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW};
const uint8_t SENSE_ACTIVE[CHANNEL_COUNT]   = {ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW};
const bool    SUPPLY_NC[CHANNEL_COUNT]      = {false, false, false, false};
#else
const uint8_t CHANNEL_WIRING[CHANNEL_COUNT] = {WIRING_SUPPLY, WIRING_SUPPLY, WIRING_SUPPLY, WIRING_BUTTON, WIRING_BUTTON};
const uint8_t RELAY_ACTIVE[CHANNEL_COUNT]   = {ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW};
const uint8_t SENSE_ACTIVE[CHANNEL_COUNT]   = {ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW, ACTIVE_LOW};
const bool    SUPPLY_NC[CHANNEL_COUNT]      = {false, false, false, false, false};
#endif

// Telegram is polled, one message per poll. Idle, the bot polls every
// BOT_MTBS. After a message arrives it polls every BOT_FAST_MTBS for
// BOT_FAST_WINDOW_MS, so a run of commands is answered promptly.
const unsigned long BOT_MTBS = 3000;
const unsigned long BOT_FAST_MTBS = 500;
const unsigned long BOT_FAST_WINDOW_MS = 30000;
// While a scan runs the bot doesn't poll at all (see main.cpp). The library
// has no "stop", so the interval is set to an hour; it must stay below
// UINT32_MAX / 10, since the library resets the connection after ten
// intervals of silence. Polling resumes POLL_RESUME_DELAY_MS after the scan
// ends, once the answer to the scan's result has been read.
const unsigned long BOT_PAUSED_MTBS = 3600000;
const unsigned long POLL_RESUME_DELAY_MS = 2000;
// A message that arrives more than this long after it was sent is not run;
// the owner gets a reply saying so (see core/msgage.h).
const long MAX_MESSAGE_AGE_S = 60;
// The boot-time backlog drain stops after 5 s with no message, and in any case
// after BOOT_DRAIN_MAX_MS, so a steady stream of messages can't hold setup().
const unsigned long BOOT_DRAIN_QUIET_MS = 5000;
const unsigned long BOOT_DRAIN_MAX_MS = 30000;
const unsigned long RESET_TIME = 36000000;  // periodic self-restart interval
const unsigned long WDT_BOOT_TIMEOUT_S = 60;    // watchdog timeout while setup() runs (ESP32/C3)
// The run-time watchdog must be longer than the longest single blocking call
// in loop(). That is a Telegram reconnect inside AsyncTelegram2: DNS lookup,
// then a TCP connect (up to TELEGRAM_IO_TIMEOUT_MS), then a TLS handshake (up
// to TELEGRAM_HANDSHAKE_TIMEOUT_S). The library's own defaults are 30 s and
// 120 s, which no sensible watchdog could cover, so both are bounded here.
const unsigned long WDT_RUN_TIMEOUT_S = 30;            // watchdog timeout once loop() is running (ESP32/C3)
const unsigned long TELEGRAM_IO_TIMEOUT_MS = 5000;     // TCP connect and socket read/write limit (ESP32/C3)
const unsigned long TELEGRAM_HANDSHAKE_TIMEOUT_S = 8;  // TLS handshake limit (ESP32/C3)
const int TELEGRAM_TLS_RX_BYTES = 2048;  // ESP8266 TLS receive buffer (default 16 KB), see telegram_bot.cpp
const int TELEGRAM_TLS_TX_BYTES = 1024;  // ESP8266 TLS send buffer
const unsigned long SLOW_CALL_MS = 2000;              // log any Telegram poll that blocks longer than this
const unsigned long WIFI_RETRY_MS = 30000;              // at boot, re-issue the Wi-Fi join this often while not connected
const unsigned long WIFI_BOOT_RESTART_MS = 10UL * 60UL * 1000UL;  // last resort: restart the chip after this long with no Wi-Fi at boot
const unsigned long OTA_WINDOW_MS = 5UL * 60UL * 1000UL;  // how long /ota keeps the OTA listener active

const uint16_t STUN_LOCAL_PORT = 41234;            // local UDP port for the /extip STUN query
const unsigned long STUN_REPLY_TIMEOUT_MS = 2000;  // wait per STUN server before trying the next

const int MAX_DEVICES = 10;             // max devices storable in the device registry
// ARP scanning (/scan, /add by IP). Requests are sent one at a time at a
// steady pace: sent in bursts, most of them never get an answer (measured on
// the owner's network, see docs/platform-notes.md).
const unsigned long ARP_REQUEST_GAP_MS = 150;  // time between two ARP requests
const unsigned long ARP_REPLY_WAIT_MS = 600;   // how long to keep looking for the answer to one request
