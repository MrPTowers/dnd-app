#include "core/map_labels.h"
#include "core/stamp_pictures.h"
#include "core/world_map_file.h"
#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace dnd;

namespace {
bool close(double a, double b, double by = 0.01) { return std::fabs(a - b) < by; }
MapLabel label(const std::string& text, double x = 500, double y = 400) {
    MapLabel l = newLabel("region");
    l.text = text;
    l.x = x;
    l.y = y;
    return l;
}
} // namespace

TEST(every_map_font_has_the_letters_names_need) {
    CHECK(mapFonts().size() == 12);
    for (const MapFont& f : mapFonts()) {
        MapLabel l = label("Áñil Ísafjörð Küste 1482 & 'x'");
        l.font = f.id;
        l.outlineWide = 0;
        CHECK(labelLetters(l, PaintLook::Painted).size() == 25);
        const auto p = drawLetter(std::string("letter:") + f.id + ":65", 0, 1),
                   o = drawLetter(std::string("letter:") + f.id + ":65", 5, 1);
        CHECK(p.w > 40 && p.w == o.w && p.h == o.h);
        const auto ink = [](const auto& q) {
            long sum = 0;
            for (std::size_t i = 3; i < q.rgba.size(); i += 4) sum += q.rgba[i];
            return sum;
        };
        CHECK(ink(p) > 0 && ink(o) > ink(p) * 13 / 10);
        CHECK(p.rgba[3] == 0 && o.rgba[3] == 0); // nothing is cut off at the edge
    }
    for (const LabelStyle& s : labelStyles())
        CHECK(std::any_of(mapFonts().begin(), mapFonts().end(),
                          [&](const MapFont& f) { return s.font == std::string(f.id); }));
}

TEST(label_letters_go_from_left_to_right_with_outlines_first) {
    const auto all = labelLetters(label("Sagar"), PaintLook::Painted);
    CHECK(all.size() == 10);
    for (std::size_t i = 0; i < 5; ++i) CHECK(all[i].at.variant == kGlow + 5 && all[i + 5].at.variant == 0);
    for (std::size_t i = 6; i < 10; ++i) CHECK(all[i].at.x > all[i - 1].at.x);
    CHECK(close(all[5].at.turn, 0));
    CHECK(all[5].color != all[0].color);
    CHECK(labelLetters(label("Sagar"), PaintLook::Ink)[5].color != all[5].color);
}

TEST(labels_bend_along_an_arc) {
    MapLabel l = label("The Brine Reaches");
    const LabelLine flat = labelLine(l);
    CHECK(close(flat.from.second, 400) && close(flat.to.first - flat.from.first, flat.long_));
    CHECK(close(flat.from.first + flat.to.first, 1000));
    bendLabel(l, 500, 400 - flat.long_ * 0.2);
    CHECK(l.bend > 1 && l.bend < 2.5);
    const LabelLine up = labelLine(l);
    CHECK(close(up.middle.second, 400 - flat.long_ * 0.2, 0.5));                    // where it was pulled to
    CHECK(close(up.from.second, 400, 0.5) && close(up.to.second, 400, 0.5));        // its ends stay on their line
    CHECK(close(up.long_, flat.long_) && up.to.first - up.from.first < flat.long_); // and its letters as they were
    const auto all = labelLetters(l, PaintLook::Painted);
    CHECK(all.front().at.turn < -0.4 && all.back().at.turn > 0.4);
    bendLabel(l, 500, 401);
    CHECK(l.bend == 0);
    bendLabel(l, 500, 5000);
    CHECK(l.bend < -3); // never further than a letter could still be read
}

TEST(a_label_is_pulled_by_its_ends) {
    MapLabel l = label("Sea of Stars");
    l.bend = 0.8;
    const LabelLine was = labelLine(l);
    const double x = was.to.first + 300, y = was.to.second + 200;
    pullLabel(l, true, x, y);
    const LabelLine now = labelLine(l);
    CHECK(close(now.from.first, was.from.first) && close(now.from.second, was.from.second));
    CHECK(close(now.to.first, x, 0.5) && close(now.to.second, y, 0.5));
    CHECK(l.spacing > 0.3 && l.turn > 0.1);
    pullLabel(l, false, now.to.first - 5, now.to.second); // never closer than the letters allow
    CHECK(close(l.spacing, kLeastSpacing) && close(labelLine(l).to.first, now.to.first));
}

TEST(labels_are_found_under_the_mouse) {
    MapLabel l = label("Sagar");
    CHECK(labelAt(l, 500, 400, 0) && !labelAt(l, 500, 600, 0));
    l.turn = 1.5707963;
    CHECK(labelAt(l, 500, 480, 2) && !labelAt(l, 580, 400, 2));
    const StampBox b = labelBox(l);
    CHECK(b.y1 - b.y0 > b.x1 - b.x0);
    CHECK(labelLetters(label(""), PaintLook::Ink).empty());
}

TEST(text_fits_on_banners_and_scrolls) {
    for (const char* id : {"banner", "scroll"})
        for (int v = 0; v < 3; ++v)
            for (const std::string text : {"Sagar", "The Very Long Name Of A Kingdom That Nobody Remembers"})
                for (const bool flip : {false, true}) {
                    MapStamp s;
                    s.id = id;
                    s.variant = v;
                    s.color = findStamp(id)->color;
                    const auto p = findStamp(id)->draw(1, false, s.color, v);
                    s.wide = p.w, s.tall = p.h;
                    s.x = 300, s.y = 300, s.size = 2, s.flip = flip;
                    s.text = text;
                    const auto all = stampLetters(s, PaintLook::Painted, {});
                    CHECK(all.size() == static_cast<std::size_t>(
                                            std::count_if(text.begin(), text.end(), [](char c) { return c != ' '; })));
                    if (all.empty()) continue;
                    for (const Letter& l : all) {
                        const auto [u, w] = toDrawing(s, l.at.x, l.at.y);
                        CHECK(u > 16 && u < s.wide - 16 && w > 5 && w < s.tall - 5);
                    }
                    if (id == std::string("banner")) CHECK(all.front().at.x < all.back().at.x);
                }
}

TEST(scale_bars_have_their_numbers) {
    MapStamp s;
    s.id = "scalebar";
    s.wide = 132, s.tall = 24;
    CHECK(stampLetters(s, PaintLook::Painted, {}).empty()); // the map has no scale
    // 0, 20, 40, 60 mi: each with its outline.
    CHECK(stampLetters(s, PaintLook::Painted, {0.5, "mi"}).size() == 2 * (1 + 2 + 2 + 4));
}

TEST(linked_labels_become_places) {
    MapLabel a = label("Port\nSaltmere", 200, 200), b = label("The Reaches", 600, 600), c = label("Only words");
    a.style = "town", a.size = 36, a.note = "Port Saltmere", b.note = "Brine Reaches";
    MapStamp town;
    town.id = "village", town.x = 200, town.y = 290;
    const auto fresh = labelPlaces({a, b, c}, {town});
    CHECK(fresh.size() == 2);
    CHECK(fresh[0].name == "Port Saltmere" && fresh[0].at.x == 200 && fresh[0].at.y == 290);
    CHECK(fresh[1].at.y == 600);
    // The user's own places stay; those of labels follow them, or go with them.
    const std::vector<MapPlace> made = {{"Saltmere", {1, 1}, "Port Saltmere"}, {"Gone", {2, 2}, "Gone"}};
    const std::vector<MapPlace> now = {{"Mine", {9, 9}, ""}, made[0], made[1], {"My Reaches", {5, 5}, "Brine Reaches"}};
    const auto out = mergeLabelPlaces(now, made, fresh);
    CHECK(out.size() == 3);
    CHECK(out[0].name == "Mine" && out[1].name == "Port Saltmere" && out[1].at.y == 290);
    CHECK(out[2].name == "My Reaches" && out[2].at.x == 5);
}

TEST(labels_are_in_the_file) {
    WorldMapFile f;
    f.paint = newWorldPaint(640, 480, 3);
    MapLabel l = label("Sea of\nStars");
    l.bend = -0.5, l.turn = 0.25, l.spacing = 0.125, l.color = 0x112233, l.outlineWide = 9, l.glow = true,
    l.note = "Stars";
    MapStamp s;
    s.id = "banner", s.text = "Sagar", s.font = "pirata", s.textColor = 0x445566;
    f.labels = {l, label("Two")};
    f.stamps = {s};
    f.placed = {{"Sea of Stars", {}, "Stars"}};
    const auto r = parseWorldMap(serializeWorldMap(f));
    CHECK(r.has_value());
    if (!r) return;
    CHECK(r->labels == f.labels && r->stamps == f.stamps);
    CHECK(r->placed.size() == 1 && r->placed[0].note == "Stars");
}

TEST(label_glow_fades_where_an_outline_stays_solid) {
    CHECK(newLabel("town").glow && !MapLabel{}.glow); // maps from before keep their outlines
    MapLabel l = label("I");
    l.outlineWide = 8;
    l.glow = false;
    const auto hard = labelLetters(l, PaintLook::Painted);
    l.glow = true;
    const auto soft = labelLetters(l, PaintLook::Painted);
    CHECK(hard.size() == 2 && soft.size() == 2 && hard[1].at.variant == 0 && soft[1].at.variant == 0);
    const auto a = drawLetter(hard[0].at.id, hard[0].at.variant, 4),
               b = drawLetter(soft[0].at.id, soft[0].at.variant, 4);
    CHECK(a.w == b.w && a.h == b.h && a.w > 0);
    const auto between = [](const stamps::Model::Picture& p) {
        int n = 0;
        for (std::size_t i = 3; i < p.rgba.size(); i += 4) n += p.rgba[i] > 20 && p.rgba[i] < 200;
        return n;
    };
    CHECK(between(b) > 3 * between(a));
}

TEST(labels_are_on_the_finished_picture_and_undone) {
    WorldMapFile f;
    f.paint = newWorldPaint(640, 480, 3);
    f.labels = {label("SAGAR", 320, 240)};
    f.labels[0].color = 0xff0000;
    f.labels[0].glow = false;
    StampPictures pictures(2);
    std::vector<std::uint8_t> px(640 * 480 * 4, 255);
    drawOverPaint(px, 640, 480, 1, f.paint, f.stamps, f.labels, f.border, f.scale, pictures);
    long red = 0, dark = 0;
    for (std::size_t i = 0; i < px.size(); i += 4) {
        red += px[i] > 240 && px[i + 1] < 15;
        dark += px[i] < 60 && px[i + 1] < 60;
    }
    CHECK(red > 1000 && dark > 1000);
    MapUndo undo;
    const auto before = f.labels;
    f.labels.clear();
    undo.labels(before);
    undo.undo(f.paint, f.stamps, f.labels);
    CHECK(f.labels == before);
    undo.redo(f.paint, f.stamps, f.labels);
    CHECK(f.labels.empty());
}
