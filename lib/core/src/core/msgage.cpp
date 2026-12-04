#include "core/msgage.h"

namespace core {

static const long MIN_VALID_TIME = 1600000000;

bool clockIsSet(long now) { return now >= MIN_VALID_TIME; }

bool isStale(long now, long sentAt, long maxAgeS) {
  return clockIsSet(now) && now - sentAt > maxAgeS;
}

std::string formatAge(long seconds) {
  if (seconds < 0) seconds = 0;
  if (seconds < 120) return std::to_string(seconds) + " s";
  if (seconds < 2 * 3600) return std::to_string(seconds / 60) + " min";
  if (seconds < 2 * 86400) return std::to_string(seconds / 3600) + " h";
  return std::to_string(seconds / 86400) + " days";
}

}  // namespace core
