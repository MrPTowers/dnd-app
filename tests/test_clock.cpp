#include "test_framework.h"

#include "core/clock.h"

TEST(clock_local_time_text) {
    const std::time_t t = std::time(nullptr);
    const std::tm local = dnd::localTime(t);
    const std::string date = dnd::localTimeText("%Y-%m-%d", t);
    CHECK(date.size() == 10 && date[4] == '-' && std::stoi(date.substr(0, 4)) == local.tm_year + 1900);
    CHECK(dnd::localTimeText("%H:%M", t).size() == 5);
    const std::string today = dnd::todayDate();
    CHECK(today.size() == 10); // (can differ from `date` only across midnight)
}
