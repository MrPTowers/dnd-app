#include "core/themes.h"
#include "test_framework.h"

#include <cstdio>
#include <set>
#include <string>

namespace {
void FAIL(const std::string& what) {
    std::fprintf(stderr, "  themes: %s\n", what.c_str());
    ++testing::failures();
}
} // namespace

TEST(themes_library) {
    const auto& list = dnd::themes();
    CHECK(list.size() >= 15);
    CHECK(std::string(list.front().id) == dnd::kDefaultTheme);
    std::set<std::string> ids;
    for (const auto& t : list) {
        CHECK(ids.insert(t.id).second); // unique ids
        // Every theme reads well: body text and muted text on every panel color, the accent on panels.
        for (const std::uint32_t panel : {t.bg, t.surface, t.raised}) {
            if (dnd::contrastRatio(t.text, panel) < 7.0) FAIL(std::string(t.id) + ": text contrast");
            if (dnd::contrastRatio(t.muted, panel) < 4.5) FAIL(std::string(t.id) + ": muted contrast");
            if (dnd::contrastRatio(t.accent, panel) < 3.0) FAIL(std::string(t.id) + ": accent contrast");
        }
        if (dnd::contrastRatio(dnd::textOn(t.accent), t.accent) < 4.5) FAIL(std::string(t.id) + ": text on accent");
        CHECK(t.light == (dnd::textOn(t.bg) != 0xfffcf4));
    }
    CHECK(dnd::findTheme("forest") != nullptr);
    CHECK(dnd::findTheme("nope") == nullptr);
    CHECK(std::string(dnd::themeOrDefault("nope").id) == "charcoal");
}

TEST(themes_colors) {
    CHECK(dnd::mixColor(0x000000, 0xffffff, 0.5) == 0x808080);
    CHECK(dnd::mixColor(0x102030, 0x102030, 0.3) == 0x102030);
    CHECK(dnd::contrastRatio(0x000000, 0xffffff) > 20.9);
    CHECK(dnd::contrastRatio(0x777777, 0x777777) < 1.01);
    CHECK(dnd::hexColor(0x0a0b0c) == "#0a0b0c");
    std::uint32_t c = 0;
    CHECK(dnd::parseHexColor("#1A2b3c", c) && c == 0x1a2b3c);
    CHECK(dnd::parseHexColor("ffffff", c) && c == 0xffffff);
    CHECK(!dnd::parseHexColor("#12345", c));
    CHECK(!dnd::parseHexColor("#12345g", c));
}

TEST(themes_frames) {
    CHECK(dnd::frames().size() >= 10);
    CHECK(std::string(dnd::frames().front().id).empty()); // the default first
    CHECK(dnd::findFrame("gilded") != nullptr && dnd::findFrame("nope") == nullptr);
    CHECK(dnd::framesJson().find("\"name\":\"Corner brackets\"") != std::string::npos);
}

TEST(themes_backgrounds) {
    CHECK(dnd::backgrounds().size() >= 8);
    for (const auto& b : dnd::backgrounds()) {
        unsigned long size = 0;
        const unsigned char* data = dnd::backgroundImage(b.id, size);
        CHECK(data != nullptr && size > 1000 && size <= 100 * 1024); // one worker storage value each
        CHECK(data && data[0] == 0xff && data[1] == 0xd8);           // a JPEG
    }
    unsigned long size = 1;
    CHECK(dnd::backgroundImage("nope", size) == nullptr && size == 0);
    CHECK(dnd::backgroundsJson().find("\"id\":\"tavern\"") != std::string::npos);
}

TEST(themes_page) {
    const std::string css = dnd::themesCss();
    CHECK(css.find("html[data-theme=\"forest\"] { --bg:#0c120e;") != std::string::npos);
    CHECK(css.find("color-scheme:light") != std::string::npos);
    const std::string json = dnd::themesJson();
    CHECK(json.find("\"id\":\"charcoal\"") != std::string::npos);
    CHECK(json.find("\"name\":\"High contrast\"") != std::string::npos);
}
