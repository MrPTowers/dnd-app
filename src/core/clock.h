#pragma once

// Local date and time as text (strftime formats), the same on Windows and Linux.

#include <ctime>
#include <string>

namespace dnd {

std::tm localTime(std::time_t t);
// "%Y-%m-%d %H:%M" and so on, for `t` (default: now) in local time.
std::string localTimeText(const char* format, std::time_t t = std::time(nullptr));
std::string todayDate(); // "2026-12-05"

} // namespace dnd
