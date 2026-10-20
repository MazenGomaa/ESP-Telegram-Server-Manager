#include "core/pollpause.h"

namespace core {

// Anything earlier means NTP hasn't set the clock yet (2020-09-13).
static const long MIN_VALID_TIME = 1600000000;

void PollPause::begin(long now) {
  active_ = true;
  known_ = now >= MIN_VALID_TIME;
  start_ = now;
  end_ = now;
}

void PollPause::end(long now) {
  active_ = false;
  end_ = now;
}

bool PollPause::discards(long messageDate) const {
  if (!known_ || messageDate < start_) return false;
  return active_ || messageDate <= end_;
}

}  // namespace core
