#include "test_framework.h"

#include "core/campaign_stats.h"

TEST(campaign_stats_record_and_store) {
    dnd::CampaignStats st;
    const std::vector<std::string> party = {"Icarus", "Mira"};
    CHECK(dnd::recordRoll(st, "Icarus: Longsword attack: 1d20 [20] + 5 = 25", party));
    CHECK(dnd::recordRoll(st, "Icarus: Longsword damage: 2d8 [6, 7] + 3 = 16", party));
    CHECK(dnd::recordRoll(st, "Icarus: Stealth: 2d20kh1 [1, (1)] + 2 = 3", party));
    CHECK(dnd::recordRoll(st, "Mira: Fire Bolt damage: 1d10 [4] = 4", party));
    CHECK(!dnd::recordRoll(st, "Goblin: Scimitar attack: 1d20 [20] + 4 = 24", party)); // not a character
    CHECK(!dnd::recordRoll(st, "Icarus: Longsword attack (sent to TaleSpire)", party));
    const auto& i = st["Icarus"];
    CHECK(i.rolls == 2 && i.nat20 == 1 && i.nat1 == 1 && i.damage == 16 && i.biggestHit == 16);
    CHECK(st["Mira"].damage == 4 && st["Mira"].rolls == 0);
    st["Mira"].kills = 2;
    st["Mira"].goldCp = dnd::coinsInCopper(5, 0, 0, 30, 1);
    const auto back = dnd::statsFromJson(dnd::statsToJson(st));
    CHECK(back.size() == 2 && back.at("Icarus") == st["Icarus"] && back.at("Mira").goldCp == 4005);
    CHECK(dnd::statsPageJson(back).find(R"("gold":40)") != std::string::npos);
    CHECK(dnd::statsFromJson("nope").empty());
}
