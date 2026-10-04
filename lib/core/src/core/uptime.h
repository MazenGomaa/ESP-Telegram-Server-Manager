#pragma once

#include <string>

namespace core {

// "Uptime: Xd Xh Xm Xs" for a millisecond count since boot.
std::string formatUptime(unsigned long uptimeMs);

}  // namespace core
