#include "core/stamp_decoration.h"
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
    for (const auto* more : {&seaThings(), &nature(), &pieces(), &decoration()})
        all.insert(all.end(), more->begin(), more->end());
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

TEST(a_scale_bar_has_round_numbers_and_fits) {
    const ScaleBar bar = scaleBarFor(0.25, 900); // 225 miles of room
    CHECK(bar.each == 50);
    CHECK(bar.parts == 4);
    CHECK(bar.pixels == 800);
    for (const double scale : {0.003, 0.07, 1.0, 13.0, 4200.0}) {
        const ScaleBar b = scaleBarFor(scale, 500);
        CHECK(b.pixels <= 500.001);
        CHECK(b.pixels > 330);
        CHECK(b.parts >= 3);
    }
    CHECK(scaleBarFor(0, 500).parts == 0);
}

TEST(a_border_leaves_the_map_free_and_can_be_drawn_in_parts) {
    for (int style = 0; style < kBorders; ++style) {
        const Sheet sheet = mapBorder(200, 150, 0x704030, style);
        const Model::Picture whole = sheet.draw(1, false);
        CHECK(whole.w == 200);
        CHECK(whole.h == 150);
        const auto solid = [&](int x, int y) { return whole.rgba[static_cast<std::size_t>(y * 200 + x) * 4 + 3]; };
        CHECK(solid(100, 75) == 0);
        CHECK(solid(100, 2) > 200); // inside every style's band
        CHECK(solid(2, 75) > 200);
        const Model::Picture part = sheet.draw(1, false, {150, 100, 50, 50});
        bool same = true;
        for (int y = 0; y < 50; ++y)
            for (int x = 0; x < 50; ++x)
                for (int c = 0; c < 4; ++c) {
                    const int a = part.rgba[static_cast<std::size_t>((y * 50 + x) * 4 + c)],
                              b = whole.rgba[static_cast<std::size_t>(((y + 100) * 200 + x + 150) * 4 + c)];
                    same = same && a - b <= 2 && b - a <= 2;
                }
        CHECK(same);
    }
}

TEST(drawn_towns_take_the_weather_and_light_up) { // #548
    using Light = Model::Finish::Light;
    const auto bright = [](const Model::Picture& p) {
        for (std::size_t i = 0; i + 3 < p.rgba.size(); i += 4)
            if (p.rgba[i] > 90 && p.rgba[i + 3] > 0) return true;
        return false;
    };
    int towns = 0;
    for (const Stamp& s : places()) {
        if (!s.dressed) continue;
        ++towns;
        const auto draw = [&](const Dress& dress) { return s.draw(1, false, s.color, 0, false, 0, dress); };
        Dress snow, rain, shining, dark;
        snow.weather = dnd::Weather::Winter;
        rain.weather = dnd::Weather::Rain;
        shining.light = dark.light = Light::Shining;
        shining.windows = 1, dark.windows = 0;
        const Model::Picture usual = draw({});
        CHECK(draw(snow).rgba != usual.rgba);
        CHECK(draw(rain).rgba != usual.rgba);
        const bool home = s.id != "opencrater" && s.id != "jungleruins" && s.id != "lostcity" && s.id != "brokenkeep";
        CHECK(bright(draw(shining)) == home);
        CHECK(!bright(draw(dark)));
    }
    CHECK(towns == 16);
}
