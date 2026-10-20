#pragma once

// The window during which Telegram polling is paused for a background scan.
// Commands sent inside it are discarded, not run late, the same as commands
// sent while the bot was offline.
//
// Times are Unix seconds: the ESP's clock (from NTP) for begin() and end(),
// Telegram's send time for discards(). Telegram only gives whole seconds, so a
// message sent in the second the pause ended is discarded too. If the clock
// isn't set when the pause begins, the window is unknown and nothing is
// discarded.

namespace core {

class PollPause {
 public:
  void begin(long now);
  void end(long now);
  bool active() const { return active_; }
  bool discards(long messageDate) const;

 private:
  bool active_ = false;
  bool known_ = false;
  long start_ = 0;
  long end_ = 0;
};

}  // namespace core
