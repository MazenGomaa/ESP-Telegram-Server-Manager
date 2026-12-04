#include "core/pollpause.h"

#include "core/msgage.h"

namespace core {

void PollPause::begin(long now) {
  active_ = true;
  known_ = clockIsSet(now);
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
