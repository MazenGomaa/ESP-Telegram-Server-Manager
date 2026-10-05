#pragma once

#include <cstddef>
#include <vector>

// Timing of a paced sweep over a range of addresses: which address to ask
// for next, which answers are still worth looking for, and when the sweep is
// over. It knows nothing about ARP or the network; the caller sends the
// requests and looks up the answers.
//
// Built to be driven from a loop that may itself be delayed (another command
// running): a request is never given up on before its answer has been looked
// for at least once after the wait has passed.

namespace core {

class PacedSweep {
 public:
  // Sweeps first..last inclusive, never asking for `skip` (the caller's own
  // address; pass -1 for none). One request every gapMs; an answer is looked
  // for until waitMs after its request.
  PacedSweep(int first, int last, int skip, unsigned long gapMs, unsigned long waitMs);

  // The address to send a request for now, or -1 if it is not time yet or
  // every request has been sent. Marks it as sent.
  int nextRequest(unsigned long now);

  // Addresses whose answer should be looked up now. An address whose wait
  // has passed is returned one last time and then dropped.
  std::vector<int> awaiting(unsigned long now);

  // Records that an address answered, so it is not returned again.
  void answered(int address);

  // Ends the sweep early: no more requests, nothing left to wait for.
  void stop();

  // True once every request has been sent and nothing is awaited.
  bool finished() const;

  // Upper bound on how long a sweep of this size takes when driven promptly.
  unsigned long expectedDurationMs() const;

 private:
  enum State : unsigned char { Unsent, Waiting, Done };

  int first_;
  int skip_;
  unsigned long gapMs_;
  unsigned long waitMs_;
  std::vector<unsigned char> state_;
  std::vector<unsigned long> sentAt_;
  size_t next_;
  bool sentAny_;
  unsigned long lastSend_;
};

}  // namespace core
