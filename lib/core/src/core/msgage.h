#pragma once

#include <string>

// How old a Telegram message is when it arrives, and whether it is too old to
// run. A command queued during an outage must not move a relay when the link
// comes back, possibly hours later, and a command the owner sent twice
// because no reply came must not run twice.
//
// Times are Unix seconds: the ESP's clock (from NTP) and Telegram's send time.

namespace core {

// False until NTP has set the clock (anything before 2020-09-13).
bool clockIsSet(long now);

// True if the message was sent more than maxAgeS seconds before now. Never
// true while the clock is unset, or for a message dated in the future.
bool isStale(long now, long sentAt, long maxAgeS);

// A short age for a reply: "45 s", "7 min", "3 h", "2 days".
std::string formatAge(long seconds);

}  // namespace core
