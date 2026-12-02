#include "test_framework.h"

#include "core/character.h"
#include "core/player_sheet.h"

#include <string>

namespace {

dnd::Character hero() {
    dnd::Character c;
    c.name = "Leif";
    c.classes = {{"Warlock", "", 3, 8, 0}};
    c.abilities = {8, 14, 13, 10, 12, 17};
    c.spellcastingAbility = "cha";
    c.maxHp = 24;
    c.hp = 24;
    c.slotsMax[0] = 2;
    c.pactSlots = 2;
    c.pactLevel = 2;
    c.resources = {{"Hex", 1, 0, true}};
    c.items = {{"Rope", 1, 10, false, false, ""}};
    c.spells = {{"Eldritch Blast", 0, true, false, "Warlock", ""}, {"Hex", 1, true, false, "Warlock", ""}};
    c.playerToken = "secret";
    c.pcNote = "Leif";
    return c;
}

std::string request(const std::string& method, const std::string& path, const std::string& body = "") {
    return method + " " + path + " HTTP/1.1\r\nHost: x\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" +
           body;
}

} // namespace

TEST(character_spell_slots_and_rests) {
    dnd::Character c = hero();
    CHECK(c.spellAttackBonus() == 5 && c.spellSaveDc() == 13);
    CHECK(dnd::spendSpellSlot(c, 1) && c.slotsUsed[0] == 1);
    CHECK(dnd::spendSpellSlot(c, 1) && c.slotsUsed[0] == 2);
    CHECK(dnd::spendSpellSlot(c, 1) && c.pactUsed == 1); // regular slots gone: a pact slot
    CHECK(!dnd::spendSpellSlot(c, 3));                   // nothing of level 3
    c.resources[0].used = 1;
    dnd::shortRest(c);
    CHECK(c.pactUsed == 0 && c.resources[0].used == 0 && c.slotsUsed[0] == 2);
    c.hp = 3;
    c.classes[0].hitDiceUsed = 3;
    dnd::longRest(c);
    CHECK(c.hp == 24 && c.slotsUsed[0] == 0 && c.classes[0].hitDiceUsed == 2);
}

TEST(character_player_token_round_trip) {
    const auto back = dnd::characterFromJson(dnd::characterToJson(hero()));
    CHECK(back && back->playerToken == "secret");
    CHECK(dnd::newPlayerToken().size() == 16 && dnd::newPlayerToken() != dnd::newPlayerToken());
}

TEST(player_sheet_json_hides_private_fields) {
    const std::string j = dnd::playerSheetJson(hero(), {{"Hex", "Curse someone."}}, {"Stealth: 12"});
    const auto has = [&j](const char* text) { return j.find(text) != std::string::npos; };
    CHECK(has(R"("name":"Leif")") && has(R"("abilities":[8,14,13,10,12,17])") && has(R"("coins":[0,0,0,0,0])"));
    CHECK(!has("secret") && !has("pcNote") && !has("playerToken"));
    CHECK(has(R"("spellDc":13)") && has(R"("Hex":"Curse someone.")") && has(R"("rolls":["Stealth: 12"])"));
}

TEST(player_actions_change_live_state) {
    dnd::Character c = hero();
    c.tempHp = 3;
    auto r = dnd::applyPlayerAction(c, R"({"op":"damage","amount":5})");
    CHECK(r.valid && r.changed && c.tempHp == 0 && c.hp == 22 && !r.summary.empty());
    r = dnd::applyPlayerAction(c, R"({"op":"damage","amount":100})");
    CHECK(c.hp == 0);
    c.deathSaveFailures = 2;
    dnd::applyPlayerAction(c, R"({"op":"heal","amount":4})");
    CHECK(c.hp == 4 && c.deathSaveFailures == 0);
    dnd::applyPlayerAction(c, R"({"op":"condition","name":"Prone","add":true})");
    r = dnd::applyPlayerAction(c, R"({"op":"condition","name":"Prone","add":true})");
    CHECK(c.conditions.size() == 1 && r.valid && !r.changed);
    dnd::applyPlayerAction(c, R"({"op":"slot","level":1,"used":9})");
    CHECK(c.slotsUsed[0] == 2); // clamped to the slots there are
    dnd::applyPlayerAction(c, R"({"op":"coins","index":3,"value":25})");
    dnd::applyPlayerAction(c, R"({"op":"addItem","name":"Torch"})");
    dnd::applyPlayerAction(c, R"({"op":"item","index":0,"quantity":3,"equipped":true})");
    CHECK(c.coins[3] == 25 && c.items.size() == 2 && c.items[0].quantity == 3 && c.items[0].equipped);
    dnd::applyPlayerAction(c, R"({"op":"removeItem","index":1})");
    dnd::applyPlayerAction(c, R"({"op":"notes","text":"Owes Brin 5 gp"})");
    CHECK(c.items.size() == 1 && c.notes == "Owes Brin 5 gp");
}

TEST(player_actions_rolls_casts_and_limits) {
    dnd::Character c = hero();
    auto r = dnd::applyPlayerAction(c, R"({"op":"roll","formula":"1d20+5","label":"Stealth"})");
    CHECK(r.valid && !r.changed && r.rollFormula == "1d20+5" && r.rollLabel == "Stealth");
    r = dnd::applyPlayerAction(c, R"({"op":"cast","index":1,"level":1})");
    CHECK(r.valid && r.changed && r.castSpell == "Hex" && r.castLevel == 1 && c.slotsUsed[0] == 1);
    r = dnd::applyPlayerAction(c, R"({"op":"cast","index":0,"level":5})");
    CHECK(r.valid && !r.changed && r.castLevel == 0);                                // a cantrip spends nothing
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"cast","index":1,"level":4})").valid); // no level 4 slot
    // What players can't touch, and nonsense, is refused.
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"set","field":"armorClass","value":30})").valid);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"resource","index":7,"used":1})").valid);
    CHECK(!dnd::applyPlayerAction(c, "not json").valid);
    CHECK(c.armorClass == 10);
}

TEST(player_sheet_requests) {
    dnd::PlayerSheetSite site;
    site.sheets["secret"] = R"({"character":{}})";
    site.viewJson = R"({"combat":false})";
    std::vector<dnd::PlayerAction> actions;
    CHECK(dnd::handlePlayerSheetRequest(request("GET", "/c/secret/"), site, actions).status == 200);
    CHECK(dnd::handlePlayerSheetRequest(request("GET", "/c/secret"), site, actions).status == 301);
    CHECK(dnd::handlePlayerSheetRequest(request("GET", "/c/secret/sheet.json"), site, actions).body ==
          site.sheets["secret"]);
    CHECK(dnd::handlePlayerSheetRequest(request("GET", "/c/secret/view.json"), site, actions).body == site.viewJson);
    CHECK(dnd::handlePlayerSheetRequest(request("GET", "/c/other/sheet.json"), site, actions).status == 404);
    CHECK(dnd::handlePlayerSheetRequest(request("POST", "/c/other/action", "{}"), site, actions).status == 404);
    CHECK(dnd::handlePlayerSheetRequest(request("POST", "/c/secret/action", "nope"), site, actions).status == 400);
    CHECK(actions.empty());
    const auto reply = dnd::handlePlayerSheetRequest(
        request("POST", "/c/secret/action", R"({"op":"roll","formula":"1d20+2","label":"Stealth","taleSpire":true})"),
        site, actions);
    CHECK(reply.status == 200 && reply.body.find("talespire://dice/") != std::string::npos);
    CHECK(actions.size() == 1 && actions[0].token == "secret");
}

TEST(player_saved_rolls) {
    dnd::Character c = hero();
    auto r = dnd::applyPlayerAction(c, R"({"op":"addRoll","name":"Sneak Attack","formula":"3d6"})");
    CHECK(r.valid && r.changed && c.customRolls.size() == 1 && c.customRolls[0].formula == "3d6");
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"addRoll","name":"Bad","formula":"3dx"})").valid);
    dnd::applyPlayerAction(c, R"({"op":"addRoll","formula":"1d4+1"})");
    CHECK(c.customRolls.size() == 2 && c.customRolls[1].name == "1d4+1"); // unnamed: the formula
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->customRolls.size() == 2 && back->customRolls[0].name == "Sneak Attack");
    CHECK(dnd::playerSheetJson(c, {}, {}).find(R"("customRolls":[{"formula":"3d6","name":"Sneak Attack"})") !=
          std::string::npos);
    dnd::applyPlayerAction(c, R"({"op":"removeRoll","index":0})");
    CHECK(c.customRolls.size() == 1 && c.customRolls[0].formula == "1d4+1");
}

TEST(player_sheet_rejects_bad_formulas) {
    dnd::PlayerSheetSite site;
    site.sheets["secret"] = "{}";
    std::vector<dnd::PlayerAction> actions;
    const auto reply = dnd::handlePlayerSheetRequest(
        request("POST", "/c/secret/action", R"({"op":"roll","formula":"2d","label":"x"})"), site, actions);
    CHECK(reply.status == 200 && reply.body.find("\"ok\":false") != std::string::npos &&
          reply.body.find("Can't roll that") != std::string::npos);
    CHECK(actions.empty());
}

TEST(player_sheet_roll_feed) {
    const std::string feed =
        dnd::rollFeedJson({{"21:42", "", "Icarus: Stealth: 1d20 [17] + 2 = 19"}, {"21:40", "DM", "1d20 [3] = 3"}});
    CHECK(feed.find(R"({"text":"Icarus: Stealth: 1d20 [17] + 2 = 19","time":"21:42","who":""})") != std::string::npos);
    CHECK(feed.find(R"("who":"DM")") != std::string::npos);
    dnd::PlayerSheetSite site;
    site.sheets["secret"] = "{}";
    site.feedJson = feed;
    std::vector<dnd::PlayerAction> actions;
    CHECK(dnd::handlePlayerSheetRequest(request("GET", "/c/secret/feed.json"), site, actions).body == feed);
    CHECK(dnd::handlePlayerSheetRequest(request("GET", "/c/nobody/feed.json"), site, actions).status == 404);
}
