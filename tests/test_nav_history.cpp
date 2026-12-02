#include "test_framework.h"

#include "core/nav_history.h"

TEST(nav_history_back_forward) {
    dnd::NavHistory h(3);
    CHECK(!h.canGoBack() && !h.canGoForward() && h.back().empty());
    h.visit("home");
    h.visit("home"); // same place: ignored
    h.visit("");
    h.visit("world");
    h.visit("notes");
    CHECK(h.places().size() == 3 && h.current() == "notes");
    CHECK(h.back() == "world" && h.back() == "home" && h.back().empty());
    CHECK(h.forward() == "world" && h.canGoForward());
    h.visit("tables"); // drops "notes"
    CHECK(h.current() == "tables" && !h.canGoForward() && h.places().size() == 3);
    h.visit("encounter"); // over the limit: "home" goes
    CHECK(h.places().front() == "world" && h.places().size() == 3);
    CHECK(h.jump(0) == "world" && h.position() == 0 && h.jump(7).empty());
}
