#include "test_framework.h"

#include "core/json_util.h"

TEST(json_util_readers) {
    const auto j =
        nlohmann::json::parse(R"({"name":"Goblin","cr":5,"hp":7.9,"speed":"30 ft","bad":"x","ok":true,"no":1})");
    CHECK(dnd::jsonString(j, "name") == "Goblin" && dnd::jsonString(j, "cr").empty());
    CHECK(dnd::jsonString(j, "missing", "?") == "?");
    CHECK(dnd::jsonText(j, "cr") == "5" && dnd::jsonText(j, "hp", "-") == "-");
    CHECK(dnd::jsonInt(j, "cr") == 5 && dnd::jsonInt(j, "hp") == 7 && dnd::jsonInt(j, "speed", -1) == -1);
    CHECK(dnd::jsonInt(j, "speed", -1, true) == 30 && dnd::jsonInt(j, "bad", -1, true) == -1);
    CHECK(dnd::jsonFlag(j, "ok") && !dnd::jsonFlag(j, "no") && !dnd::jsonFlag(j, "missing"));
    // Not an object: the fallbacks.
    const auto list = nlohmann::json::array({1, 2});
    CHECK(dnd::jsonString(list, "name", "x") == "x" && dnd::jsonInt(list, "cr", 3) == 3 && !dnd::jsonFlag(list, "ok"));
}
