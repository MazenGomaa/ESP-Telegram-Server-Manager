#include "core/uptime.h"

namespace core {

std::string formatUptime(unsigned long uptimeMs) {
  unsigned long totalSeconds = uptimeMs / 1000;
  unsigned long days = totalSeconds / 86400;
  unsigned long hours = (totalSeconds % 86400) / 3600;
  unsigned long minutes = (totalSeconds % 3600) / 60;
  unsigned long seconds = totalSeconds % 60;

  return "Uptime: " + std::to_string(days) + "d " + std::to_string(hours) + "h " +
         std::to_string(minutes) + "m " + std::to_string(seconds) + "s";
}

}  // namespace core
