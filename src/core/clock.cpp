#include "core/clock.h"

namespace dnd {

std::tm localTime(std::time_t t) {
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    return local;
}

std::string localTimeText(const char* format, std::time_t t) {
    const std::tm local = localTime(t);
    char buffer[64];
    const std::size_t n = std::strftime(buffer, sizeof(buffer), format, &local);
    return std::string(buffer, n);
}

std::string todayDate() { return localTimeText("%Y-%m-%d"); }

} // namespace dnd
