#include "core/campaign_bundle.h"
#include "core/recents.h"
#include "core/settings.h"
#include "test_framework.h"

TEST(recents_use) { // #544
    std::string line;
    CHECK(dnd::useKey(line, "a", 2, 3) && dnd::useKey(line, "b", 2, 3) && dnd::useKey(line, "c", 2, 3));
    CHECK(line == "c|b|a");
    CHECK(!dnd::useKey(line, "b", 2, 3) && line == "c|b|a"); // in sight: it stays where it is
    CHECK(dnd::useKey(line, "a", 2, 3) && line == "a|c|b");  // out of sight: to the front
    CHECK(dnd::useKey(line, "d", 2, 3) && line == "d|a|c");
}

TEST(recents_favorites) {
    std::string line;
    dnd::toggleKey(line, "forest");
    dnd::toggleKey(line, "My tower, old.png");
    CHECK(line == "forest|My tower, old.png");
    CHECK(dnd::hasKey(line, "forest") && !dnd::hasKey(line, "for"));
    dnd::toggleKey(line, "forest");
    CHECK(line == "My tower, old.png");
    CHECK(dnd::keyList("|a||b|a").size() == 2 && dnd::keyList("").empty()); // edited by hand
}

TEST(recents_in_settings) {
    dnd::Settings s;
    s.groundRecent = "forest|hills";
    s.groundFavorites = "swamp";
    s.stampRecent = "tree|own:My tower, old.png";
    s.buildingFavorites = "cityinn";
    s.lightRecent = "citylamp";
    dnd::Config cfg;
    s.writeTo(cfg);
    dnd::Settings back;
    back.readFrom(cfg);
    CHECK(back.groundRecent == s.groundRecent && back.groundFavorites == "swamp");
    CHECK(back.stampRecent == s.stampRecent && back.buildingFavorites == "cityinn" && back.lightRecent == "citylamp");
    CHECK(dnd::isMovableSetting("ground_recent") && dnd::isMovableSetting("ground_favorites")); // they move along
}
