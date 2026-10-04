#include <Arduino.h>

#include "uptime.h"

String formatUptime() {
  unsigned long totalSeconds = millis() / 1000;
  unsigned long days = totalSeconds / 86400;
  unsigned long hours = (totalSeconds % 86400) / 3600;
  unsigned long minutes = (totalSeconds % 3600) / 60;
  unsigned long seconds = totalSeconds % 60;

  String result = "Uptime: ";
  result += String(days) + "d ";
  result += String(hours) + "h ";
  result += String(minutes) + "m ";
  result += String(seconds) + "s";
  return result;
}
