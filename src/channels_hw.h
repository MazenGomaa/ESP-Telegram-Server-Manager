#pragma once

#include "core/channels.h"

// ESP32/C3 only. Connects core::Channels to the real pins (config.h) and to
// NVS. All channel behaviour lives in lib/core; this file only does I/O.

// Call first thing in setup(): drives every relay pin to its correct level,
// restoring latched relays.
void setupChannels();

core::Channels &channels();
