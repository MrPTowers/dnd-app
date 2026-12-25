#include "core/stamps.h"
#include "test_framework.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

using namespace dnd::stamps;

TEST(every_place_draws_in_both_looks) {
    std::set<std::string> ids;
    for (const Stamp& s : places()) {
        CHECK(ids.insert(s.id).second);
        CHECK(!s.name.empty());
        std::set<std::vector<std::uint8_t>> seen;
        for (int v = 0; v < s.variants; ++v)
            for (const bool parchment : {false, true}) {
                Model m(11);
                s.build(m, s.color, v);
                Model::Finish f = s.finish;
                f.parchment = parchment;
                const Model::Picture p = m.draw(1, f);
                CHECK(p.w > 20);
                CHECK(p.h > 20);
                CHECK(p.w < 200);
                CHECK(p.h < 200);
                CHECK(seen.insert(p.rgba).second);
            }
    }
}

TEST(a_places_color_changes_what_it_looks_like) {
    for (const Stamp& s : places()) {
        Model a(11), b(11);
        s.build(a, s.color, 0);
        s.build(b, 0x3050c0, 0);
        CHECK(a.draw(1, s.finish).rgba != b.draw(1, s.finish).rgba);
    }
}
