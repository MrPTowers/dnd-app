#include "test_framework.h"

#include "core/settings.h"
#include "core/user_paths.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>

namespace {
dnd::EnvLookup fakeEnv(std::map<std::string, std::string> vars) {
    return [vars](const char* name) -> const char* {
        const auto it = vars.find(name);
        return it == vars.end() ? nullptr : it->second.c_str();
    };
}
} // namespace

TEST(user_paths_override_and_fallbacks) {
    CHECK(dnd::userConfigDirFor(fakeEnv({{"DND_APP_CONFIG_DIR", "/tmp/x"}, {"HOME", "/h"}})) == "/tmp/x");
    CHECK(dnd::userConfigDirFor(fakeEnv({})) == "dnd-app-config");
#if !defined(_WIN32) && !defined(__APPLE__)
    CHECK(dnd::userConfigDirFor(fakeEnv({{"HOME", "/home/u"}})) == "/home/u/.config/dnd-app");
    CHECK(dnd::userConfigDirFor(fakeEnv({{"HOME", "/home/u"}, {"XDG_CONFIG_HOME", "/cfg"}})) == "/cfg/dnd-app");
    CHECK(dnd::userConfigDirFor(fakeEnv({{"HOME", "/home/u"}, {"XDG_CONFIG_HOME", ""}})) == "/home/u/.config/dnd-app");
#endif
}

TEST(settings_defaults_then_user_override) {
    const std::string defaults = "test_defaults.conf", user = "test_user.conf";
    {
        std::ofstream d(defaults);
        d << "spell_list=data/list.txt\nfivetools_data_dir=5etools/data\ntheme=1\n";
        std::ofstream u(user);
        u << "theme=0\nfont_scale=1.25\nanimations=0\nwindow_width=300\n";
    }
    auto s = dnd::loadSettings(defaults, user);
    CHECK(s.theme == "charcoal"); // the old numbered setting still reads
    CHECK(s.fontScale > 1.24f && s.fontScale < 1.26f);
    CHECK(!s.animations);
    CHECK(s.windowWidth == 800); // clamped to the minimum
    CHECK(s.spellList == "data/list.txt");

    s.spellList = "/abs/list.txt";
    s.maximized = true;
    CHECK(s.quickToolsTab == "dice");
    s.quickToolsTab = "spells";
    CHECK(dnd::saveSettings(s, user));
    const auto again = dnd::loadSettings(defaults, user);
    CHECK(again.spellList == "/abs/list.txt" && again.maximized);
    CHECK(again.quickToolsTab == "spells");
    s.theme = "forest";
    CHECK(dnd::saveSettings(s, user));
    CHECK(dnd::loadSettings(defaults, user).theme == "forest");

    std::remove(defaults.c_str());
    std::remove(user.c_str());
}

TEST(settings_bad_values_fall_back) {
    dnd::Config cfg;
    cfg.set("theme_id", "no-such-theme");
    cfg.set("font_scale", "huge");
    cfg.set("viewports", "maybe");
    dnd::Settings s;
    s.readFrom(cfg);
    CHECK(s.theme == "charcoal");
    CHECK(s.fontScale == 1.0f);
    CHECK(s.viewports);
}

TEST(settings_zoom_steps) {
    CHECK(dnd::zoomStep(1.0f, 1) == 1.1f);
    CHECK(dnd::zoomStep(1.1f, 1) == 1.25f);
    CHECK(dnd::zoomStep(1.5f, 1) == 1.5f);
    CHECK(dnd::zoomStep(1.0f, -1) == 0.9f);
    CHECK(dnd::zoomStep(0.8f, -1) == 0.8f);
    CHECK(dnd::zoomStep(1.15f, 1) == 1.25f); // an old text size between steps
    CHECK(dnd::zoomStep(1.15f, -1) == 1.1f);
}

TEST(settings_colorblind_round_trip) {
    dnd::Settings s;
    CHECK(!s.colorblind);
    s.colorblind = true;
    dnd::Config cfg;
    s.writeTo(cfg);
    dnd::Settings back;
    back.readFrom(cfg);
    CHECK(back.colorblind);
}

TEST(settings_music_bot_command_round_trip) { // #473
    dnd::Settings s;
    CHECK(s.musicBotCommand.empty());
    s.musicBotCommand = "/play";
    CHECK(s.setup.empty()); // never seen: a first start opens the setup
    s.setup = "later";
    s.sharedPages = true;
    dnd::Config cfg;
    s.writeTo(cfg);
    dnd::Settings back;
    back.readFrom(cfg);
    CHECK(back.musicBotCommand == "/play");
    CHECK(back.setup == "later");
    CHECK(back.sharedPages);
}

TEST(settings_ambience_volume) { // #338
    dnd::Settings s;
    CHECK(s.ambienceVolume > 0.79f && s.ambienceVolume < 0.81f);
    s.ambienceVolume = 0.25f;
    s.stingerVolume = 0.4f; // #477
    dnd::Config cfg;
    s.writeTo(cfg);
    dnd::Settings back;
    back.readFrom(cfg);
    CHECK(back.ambienceVolume > 0.24f && back.ambienceVolume < 0.26f);
    CHECK(back.stingerVolume > 0.39f && back.stingerVolume < 0.41f);
    back.ambienceVolume = 3.0f;
    back.clamp();
    CHECK(back.ambienceVolume == 1.0f);
}
