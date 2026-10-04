#include <Arduino.h>

#include "core/uptime.h"

#include "uptime.h"

String formatUptime() {
  return String(core::formatUptime(millis()).c_str());
}
