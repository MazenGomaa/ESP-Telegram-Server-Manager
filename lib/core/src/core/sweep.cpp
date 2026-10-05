#include "core/sweep.h"

namespace core {

PacedSweep::PacedSweep(int first, int last, int skip, unsigned long gapMs, unsigned long waitMs)
    : first_(first), skip_(skip), gapMs_(gapMs), waitMs_(waitMs), next_(0), sentAny_(false), lastSend_(0) {
  size_t count = last >= first ? (size_t)(last - first + 1) : 0;
  state_.assign(count, Unsent);
  sentAt_.assign(count, 0);
}

int PacedSweep::nextRequest(unsigned long now) {
  // The address we must not ask for costs no time: step over it.
  while (next_ < state_.size() && first_ + (int)next_ == skip_) {
    state_[next_] = Done;
    next_++;
  }
  if (next_ >= state_.size()) return -1;
  if (sentAny_ && now - lastSend_ < gapMs_) return -1;

  state_[next_] = Waiting;
  sentAt_[next_] = now;
  lastSend_ = now;
  sentAny_ = true;
  return first_ + (int)next_++;
}

std::vector<int> PacedSweep::awaiting(unsigned long now) {
  std::vector<int> addresses;
  for (size_t i = 0; i < next_; i++) {
    if (state_[i] != Waiting) continue;
    addresses.push_back(first_ + (int)i);
    // Past its wait: this is the last look. Dropping it only after it has
    // been returned means a caller that was held up still checks it once.
    if (now - sentAt_[i] > waitMs_) state_[i] = Done;
  }
  return addresses;
}

void PacedSweep::answered(int address) {
  int i = address - first_;
  if (i < 0 || (size_t)i >= state_.size()) return;
  if (state_[i] == Waiting) state_[i] = Done;
}

void PacedSweep::stop() {
  for (size_t i = 0; i < state_.size(); i++) state_[i] = Done;
  next_ = state_.size();
}

bool PacedSweep::finished() const {
  if (next_ < state_.size()) {
    // Only the skipped address may remain unsent at the very end.
    for (size_t i = next_; i < state_.size(); i++) {
      if (first_ + (int)i != skip_) return false;
    }
  }
  for (size_t i = 0; i < next_; i++) {
    if (state_[i] == Waiting) return false;
  }
  return true;
}

unsigned long PacedSweep::expectedDurationMs() const {
  if (state_.empty()) return 0;
  return (unsigned long)(state_.size() - 1) * gapMs_ + waitMs_;
}

}  // namespace core
