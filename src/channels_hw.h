#pragma once

#include <Arduino.h>

#include "core/channels.h"

// Connects core::Channels to the real pins (config.h) and to storage: NVS on
// ESP32/C3, the EEPROM flash sector on ESP8266. All channel behaviour lives in
// lib/core; this file only does I/O.

// Call first thing in setup(): drives every relay pin to its correct level,
// restoring supply relays to their saved state.
void setupChannels();

core::Channels &channels();

#if defined(ARDUINO_ARCH_ESP32)
// What the pins read at the very start of setupChannels(), before anything
// was driven: a diagnostic for what happened to them across the last reset.
// "-" marks a channel with no such pin.
//   relay: "1=E 2=r ..."  E = still at its energised level, r = released
//   sense: "1=H 2=L ..."  raw level
String bootRelaySnapshot();
String bootSenseSnapshot();
#endif
