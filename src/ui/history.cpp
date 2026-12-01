#include "ui/history.h"

#include <ctime>

namespace MyApp {

namespace {
std::deque<HistoryEntry>& entries() {
    static std::deque<HistoryEntry> list;
    return list;
}
constexpr std::size_t kMaxEntries = 200;

std::string nowHHMM() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[8];
    std::strftime(buffer, sizeof(buffer), "%H:%M", &local);
    return buffer;
}
} // namespace

void PushHistory(const std::string& pageId, const std::string& icon, const std::string& tool, const std::string& text,
                 bool hidden) {
    auto& list = entries();
    list.push_front({nowHHMM(), icon, tool, text, pageId, hidden});
    if (list.size() > kMaxEntries) list.pop_back();
}

const std::deque<HistoryEntry>& History() { return entries(); }

void ClearHistory() { entries().clear(); }

void RestoreHistory(std::deque<HistoryEntry> list) {
    entries() = std::move(list);
    while (entries().size() > kMaxEntries) entries().pop_back();
}

} // namespace MyApp
