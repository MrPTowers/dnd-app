#include "core/talespire.h"
#include "test_framework.h"

TEST(talespire_dice_links) {
    auto r = dnd::taleSpireRoll("Goblin 2: Scimitar", "1d20 + 4");
    CHECK(r.has_value());
    CHECK(r->url == "talespire://dice/Goblin%202%20Scimitar:1d20+4");
    CHECK(r->note.empty());
    CHECK(dnd::taleSpireRoll("", "2d6+1d4-1")->url == "talespire://dice/2d6+1d4-1");
    CHECK(dnd::taleSpireRoll("", "d20+d4")->dice == "1d20+1d4");
    r = dnd::taleSpireRoll("Save", "2d20kh1+3");
    CHECK(r.has_value());
    CHECK(r->dice == "2d20+3");
    CHECK(r->note.find("advantage") == 0);
    CHECK(dnd::taleSpireRoll("", "2d20kl1")->note.find("disadvantage") == 0);
    CHECK(!dnd::taleSpireRoll("", "4d6kh3").has_value());
    CHECK(!dnd::taleSpireRoll("", "1d6!").has_value());
    CHECK(!dnd::taleSpireRoll("", "(1d8+2)*2").has_value());
    CHECK(!dnd::taleSpireRoll("", "4dF").has_value());
    CHECK(!dnd::taleSpireRoll("", "").has_value());
}
