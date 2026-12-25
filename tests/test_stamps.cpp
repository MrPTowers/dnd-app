#include "core/stamps.h"
#include "test_framework.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

using namespace dnd::stamps;

namespace {

std::vector<Stamp> everything() {
    std::vector<Stamp> all = places();
    for (const auto* more : {&seaThings(), &nature(), &pieces()}) all.insert(all.end(), more->begin(), more->end());
    return all;
}

} // namespace

TEST(every_stamp_draws_in_both_looks) {
    std::set<std::string> ids;
    for (const Stamp& s : everything()) {
        CHECK(ids.insert(s.id).second);
        CHECK(!s.name.empty());
        std::set<std::vector<std::uint8_t>> seen;
        for (int v = 0; v < s.variants; ++v)
            for (const bool parchment : {false, true}) {
                const Model::Picture p = s.draw(1, parchment, s.color, v);
                CHECK(p.w > 20);
                CHECK(p.h > 20);
                CHECK(p.w < 200);
                CHECK(p.h < 200);
                CHECK(seen.insert(p.rgba).second);
            }
    }
}

TEST(a_stamps_color_changes_what_it_looks_like) {
    for (const Stamp& s : everything()) {
        CHECK(s.draw(1, false, s.color, 0).rgba != s.draw(1, false, 0x30a050, 0).rgba);
    }
}
