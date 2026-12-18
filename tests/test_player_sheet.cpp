#include "test_framework.h"

#include "core/character.h"
#include "core/effect_table.h"
#include "core/player_sheet.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>

#include <set>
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
    c.items = {{"Rope", 1,  10, false, false, "",    0, false, std::nullopt, "", "", "", "", "",
                "",     "", 0,  false, "",    false, 0, 0,     "",           ""}};
    c.spells = {{"Eldritch Blast", 0, true, false, "Warlock", "", 0, 0, false, "", 0, "", ""},
                {"Hex", 1, true, false, "Warlock", "", 0, 0, false, "", 0, "", ""}};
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
    CHECK(has(R"("Hex":"Curse someone.")") && has(R"("rolls":["Stealth: 12"])"));
    // The rest of the party sees no notes, inventory, money or rolls.
    dnd::Character c = hero();
    c.notes = "Owes Brin 5 gp";
    c.coins[3] = 40;
    const std::string pub = dnd::playerSheetJson(c, {}, {"Stealth: 12"}, false);
    CHECK(pub.find("Owes Brin") == std::string::npos && pub.find("Rope") == std::string::npos &&
          pub.find("40") == std::string::npos && pub.find("Stealth: 12") == std::string::npos);
    CHECK(pub.find(R"("name":"Leif")") != std::string::npos);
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
    site.party.push_back(
        {"secret", R"({"character":{"name":"Icarus"}})", R"({"character":{"name":"Icarus","public":1}})"});
    site.party.push_back({"", "", R"({"character":{"name":"Aurel"}})"});
    site.viewJson = R"({"combat":false})";
    std::vector<dnd::PlayerAction> actions;
    CHECK(dnd::handlePlayerSiteRequest(request("GET", "/c/secret/"), "abcd2345", site, actions).status == 200);
    CHECK(dnd::handlePlayerSiteRequest(request("GET", "/c/secret"), "abcd2345", site, actions).status == 301);
    const auto sw = dnd::handlePlayerSiteRequest(request("GET", "/c/secret/sw.js"), "abcd2345", site, actions);
    CHECK(sw.status == 200 && sw.body.find("caches.open") != std::string::npos); // offline pages
    // Installable page (#334): the manifest is named after the view's appName; the icon is a PNG.
    auto manifest = nlohmann::json::parse(
        dnd::handlePlayerSiteRequest(request("GET", "/c/secret/manifest.json"), "abcd2345", site, actions).body);
    CHECK(manifest["name"] == "DnD Toolbox" && manifest["start_url"] == "./" &&
          manifest["icons"][0]["src"] == "icon.png");
    CHECK(nlohmann::json::parse(dnd::playerPageManifest(R"({"appName":"The Halting Problem"})"))["short_name"] ==
          "The Halting Problem");
    const auto icon = dnd::handlePlayerSiteRequest(request("GET", "/c/secret/icon.png"), "abcd2345", site, actions);
    CHECK(icon.status == 200 && icon.contentType == "image/png" && icon.body.compare(1, 3, "PNG") == 0 &&
          icon.body.size() > 1000);
    CHECK(dnd::playerPageIconBase64().compare(0, 4, "iVBO") == 0);
    // The bundled sheet backgrounds (#427): bg-<id>.jpg, and the Worker's copy (base64 by id).
    const auto bg = dnd::handlePlayerSiteRequest(request("GET", "/c/secret/bg-tavern.jpg"), "abcd2345", site, actions);
    CHECK(bg.status == 200 && bg.contentType == "image/jpeg" && bg.body.size() > 1000 &&
          static_cast<unsigned char>(bg.body[0]) == 0xff);
    CHECK(dnd::handlePlayerSiteRequest(request("GET", "/c/secret/bg-nope.jpg"), "abcd2345", site, actions).status !=
          200);
    CHECK(nlohmann::json::parse(dnd::playerPageBackgroundsJson()).contains("tavern"));
    // A player's own picture (#428) rides in the portraits under "#bg:<id>": served as bg-<id>.jpg, not as a portrait.
    site.portraitsJson =
        std::make_shared<const std::string>(R"({"Icarus":"data:image/png;base64,AA","#bg:own-0011aabb":"/9j/4A=="})");
    const auto ownBg =
        dnd::handlePlayerSiteRequest(request("GET", "/c/secret/bg-own-0011aabb.jpg"), "abcd2345", site, actions);
    CHECK(ownBg.status == 200 && ownBg.body == std::string("\xff\xd8\xff\xe0", 4));
    const auto portraits =
        dnd::handlePlayerSiteRequest(request("GET", "/c/secret/portraits.json"), "abcd2345", site, actions);
    CHECK(portraits.body.find("#bg:") == std::string::npos && portraits.body.find("Icarus") != std::string::npos);
    site.portraitsJson = nullptr;
    const std::string own =
        dnd::handlePlayerSiteRequest(request("GET", "/c/secret/live.json"), "abcd2345", site, actions).body;
    CHECK(
        own.find(
            R"("party":[{"own":true,"sheet":{"character":{"name":"Icarus"}}},{"own":false,"sheet":{"character":{"name":"Aurel"}}}])") !=
        std::string::npos);
    CHECK(own.find(R"("view":{"combat":false})") != std::string::npos && own.find(R"("feed":[])") != std::string::npos);
    const std::string shared =
        dnd::handlePlayerSiteRequest(request("GET", "/abcd2345/live.json"), "abcd2345", site, actions).body;
    CHECK(shared.find(R"("public":1)") != std::string::npos && shared.find(R"("own":true)") == std::string::npos);
    CHECK(dnd::handlePlayerSiteRequest(request("POST", "/abcd2345/action", "{}"), "abcd2345", site, actions).status ==
          405);
    CHECK(dnd::handlePlayerSiteRequest(request("POST", "/c/other/action", "{}"), "abcd2345", site, actions).status ==
          404);
    CHECK(dnd::handlePlayerSiteRequest(request("POST", "/c/secret/action", "nope"), "abcd2345", site, actions).status ==
          400);
    CHECK(actions.empty());
    const auto reply = dnd::handlePlayerSiteRequest(
        request("POST", "/c/secret/action", R"({"op":"roll","formula":"1d20+2","label":"Stealth","taleSpire":true})"),
        "abcd2345", site, actions);
    CHECK(reply.status == 200 && reply.body.find("talespire://dice/") != std::string::npos);
    CHECK(actions.size() == 1 && actions[0].token == "secret");
    // The player Symbiote puts the dice in TaleSpire's tray itself.
    CHECK(reply.body.find(R"("dice":"1d20+2")") != std::string::npos &&
          reply.body.find(R"("name":"Stealth")") != std::string::npos);
    // TaleSpire can't keep the highest 3 of 4d6: the app rolls it instead.
    const auto kept = dnd::handlePlayerSiteRequest(
        request("POST", "/c/secret/action", R"({"op":"roll","formula":"4d6kh3","label":"Stats","taleSpire":true})"),
        "abcd2345", site, actions);
    CHECK(kept.body.find("dice") == std::string::npos && actions.size() == 2 &&
          actions[1].body.find(R"("taleSpire":false)") != std::string::npos);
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
    site.party.push_back({"secret", "{}", "{}"});
    std::vector<dnd::PlayerAction> actions;
    const auto reply = dnd::handlePlayerSiteRequest(
        request("POST", "/c/secret/action", R"({"op":"roll","formula":"2d","label":"x"})"), "abcd2345", site, actions);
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
    site.party.push_back({"secret", "{}", "{}"});
    site.feedJson = feed;
    std::vector<dnd::PlayerAction> actions;
    CHECK(dnd::handlePlayerSiteRequest(request("GET", "/c/secret/live.json"), "abcd2345", site, actions)
              .body.find(feed) != std::string::npos);
    CHECK(dnd::handlePlayerSiteRequest(request("GET", "/c/nobody/live.json"), "abcd2345", site, actions).status == 404);
}

TEST(player_sheet_edit_and_undo) {
    dnd::Character c = hero();
    const int oldMax = c.maxHp;
    auto r = dnd::applyPlayerAction(c, R"({"op":"edit","character":{"maxHp":40,"abilities":[8,14,13,10,12,18],
        "spells":[{"name":"Eldritch Blast","level":0},{"name":"Hex","level":1},{"name":"Fireball","level":3,"prepared":true}],
        "skills":{"Arcana":2,"Stealth":1},"initiativeOverride":null,"slotsMax":[4,3,2,0,0,0,0,0,0]}})");
    CHECK(r.valid && r.changed && c.maxHp == 40 && c.abilities[5] == 18 && c.spells.size() == 3);
    CHECK(c.skillLevel("Arcana") == 2 && c.slotsMax[2] == 2);
    CHECK(c.playerChanges.size() == 1);
    const std::string& summary = c.playerChanges[0].summary;
    CHECK(summary.find("max HP " + std::to_string(oldMax) + " -> 40") != std::string::npos);
    CHECK(summary.find("CHA 17 -> 18") != std::string::npos &&
          summary.find("added the spell Fireball") != std::string::npos);
    CHECK(summary.find("Arcana not proficient -> expertise") != std::string::npos);
    // The change log survives a save, and the player page never sees it.
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->playerChanges.size() == 1 && back->playerChanges[0].summary == summary);
    CHECK(dnd::playerSheetJson(c, {}, {}).find("playerChanges") == std::string::npos);
    // A second change, then undo the first: only the first one's fields go back.
    dnd::applyPlayerAction(c, R"({"op":"edit","character":{"speed":35}})");
    CHECK(c.speed == 35 && c.playerChanges.size() == 2);
    CHECK(dnd::undoPlayerChange(c, 0));
    CHECK(c.maxHp == oldMax && c.abilities[5] == 17 && c.spells.size() == 2 && c.speed == 35);
    CHECK(c.playerChanges.size() == 1 && c.playerToken == hero().playerToken);
    // Nothing changed: nothing recorded.
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"edit","character":{"speed":35}})").changed);
    CHECK(!dnd::undoPlayerChange(c, 5));
}

TEST(player_sheet_level_up_edit) {
    dnd::Character c = hero();
    // What the page's Level up sends: one edit, then a heal for the new hit points.
    dnd::applyPlayerAction(
        c, R"({"op":"edit","character":{"classes":[{"name":"Warlock","subclass":"","level":4,"hitDie":8}],
        "maxHp":31,"features":[{"name":"Ability Score Improvement","source":"Warlock 4","text":"+2"}]}})");
    dnd::applyPlayerAction(c, R"({"op":"heal","amount":7})");
    CHECK(c.level() == 4 && c.maxHp == 31 && c.hp == 31);
    CHECK(c.playerChanges.size() == 1);
    const std::string& summary = c.playerChanges[0].summary;
    CHECK(summary.find("Warlock 3 -> 4") != std::string::npos && summary.find("changed classes") == std::string::npos);
    CHECK(summary.find("added the feature Ability Score Improvement") != std::string::npos);
    // Undo: back to level 3, and HP no higher than the old max.
    CHECK(dnd::undoPlayerChange(c, 0));
    CHECK(c.level() == 3 && c.maxHp == 24 && c.hp == 24 && c.playerChanges.empty());
}

TEST(player_sheet_json_spell_and_feature_details) {
    dnd::Character c;
    c.name = "Ash";
    c.classes = {{"Wizard", "", 3, 6, 0}};
    c.spells = {{"Fire Bolt", 0, false, false, "", "", 0, 0, false, "", 0, "", ""}};
    c.features = {{"Arcane Recovery", "Wizard 1", "Once a day as an action you recover slots."}};
    const std::string text =
        "# Fire Bolt\n\n*Evocation cantrip*\n\n**Casting Time:** 1 action  \n**Range:** 120 feet  \n\n"
        "Make a ranged spell attack. It takes 1d10 fire damage.\n";
    const auto j = nlohmann::json::parse(dnd::playerSheetJson(c, {{"Fire Bolt", text}}, {}));
    const auto& s = j["character"]["spells"][0];
    CHECK(s["time"] == "1 action" && s["range"] == "120 feet" && s["school"] == "Evocation cantrip");
    CHECK(s["attack"] == true && s["save"].get<std::string>().empty() && s["dice"] == "1d10" && s["activation"] == 1);
    CHECK(s["upcast"] == false && s["higher"] == ""); // a cantrip: no rows under higher slot levels (#495)
    const auto& f = j["character"]["features"][0];
    CHECK(f["activation"] == 1 && f["group"] == 0);
    // Spell Sniper doubles an attack spell's range on the page (#372).
    c.features.push_back({"Spell Sniper", "Feat", ""});
    const auto sniper = nlohmann::json::parse(dnd::playerSheetJson(c, {{"Fire Bolt", text}}, {}));
    CHECK(sniper["character"]["spells"][0]["range"] == "240 feet");
    // A spell that gets stronger with a higher slot: the page lists it again under each one (#495).
    c.spells[0].name = "Magic Missile";
    c.spells[0].level = 1;
    const auto missile = nlohmann::json::parse(dnd::playerSheetJson(
        c,
        {{"Magic Missile", "# Magic Missile\n\nThree darts, 1d4+1 each.\n\n## At Higher Levels\n\nWhen you cast "
                           "this spell using a spell slot of 2nd level or higher, the spell creates one more dart "
                           "for each slot level above 1st.\n"}},
        {}));
    CHECK(missile["character"]["spells"][0]["upcast"] == true &&
          missile["character"]["spells"][0]["higher"].get<std::string>().rfind("When you cast", 0) == 0);
}

TEST(player_sheet_portraits_json) {
    const auto root = std::filesystem::temp_directory_path() / "dnd_portraits_test";
    std::filesystem::create_directories(root / "portraits");
    { std::ofstream(root / "portraits" / "Ash.png", std::ios::binary) << "abcd"; }
    dnd::Character ash, web;
    ash.name = "Ash";
    ash.file = (root / "Ash.json").string();
    ash.portrait = "portraits/Ash.png";
    web.name = "Web";
    web.portrait = "https://example.com/a.png";
    const auto j = nlohmann::json::parse(dnd::portraitsJson({ash, web}));
    CHECK(j.size() == 1 && j["Ash"] == "data:image/png;base64,YWJjZA==");
    CHECK(nlohmann::json::parse(dnd::playerSheetJson(ash, {}, {}))["character"]["portrait"] == true);
    // A player's own background picture (#428) comes along, by its id.
    std::filesystem::create_directories(root / "backgrounds");
    { std::ofstream(root / "backgrounds" / "own-0011aabb.jpg", std::ios::binary) << "jpeg"; }
    ash.lookImage = "own-0011aabb";
    CHECK(nlohmann::json::parse(dnd::portraitsJson({ash, web}))["#bg:own-0011aabb"] == "anBlZw==");
    std::filesystem::remove_all(root);
}

TEST(dm_notes_stay_off_the_player_page) {
    dnd::Character c;
    c.name = "Leif";
    c.notes = "Grew up in Arcas.";
    c.dmNotes = "Secretly the heir of House Vesper.";
    CHECK(dnd::playerSheetJson(c, {}, {}, true).find("House Vesper") == std::string::npos);
    CHECK(dnd::playerSheetJson(c, {}, {}, false).find("House Vesper") == std::string::npos);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->dmNotes == c.dmNotes);
}

TEST(character_builder_slot) {
    dnd::Character c;
    c.name = "New Character";
    c.edition = 2024;
    c.buildState = "building";
    c.buildRules = R"({"level":3,"methods":["array","bogus"],"books":"core","otherHomebrew":false})";
    const auto rules = dnd::builderRules(c);
    CHECK(rules["level"] == 3 && rules["methods"] == nlohmann::json::array({"array"}) && rules["books"] == "core");
    CHECK(rules["worldHomebrew"] == true && rules["otherHomebrew"] == false);
    CHECK(dnd::builderRulesText(c) == "Level 3, 2024 rules, standard array, core books, world homebrew");
    // Drafts are saved quietly; submitting applies the sheet and waits for the DM.
    auto r = dnd::applyPlayerAction(c, R"({"op":"buildDraft","draft":{"step":"species","species":"Elf"}})");
    CHECK(r.valid && r.changed && r.summary.empty() && c.buildDraft.find("Elf") != std::string::npos);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->buildState == "building" && back->buildDraft == c.buildDraft &&
          dnd::builderRules(*back)["level"] == 3);
    r = dnd::applyPlayerAction(c, R"({"op":"buildSubmit","character":{"name":"Iri","species":"Elf"}})");
    CHECK(r.valid && c.buildState == "pending" && c.species == "Elf" && c.name == "Iri" && !r.summary.empty());
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"buildDraft","draft":{}})").valid); // waits for the DM
    // A finished sheet keeps no builder fields in its file.
    c.buildState.clear();
    CHECK(dnd::characterToJson(c).find("buildRules") == std::string::npos);
}

TEST(cast_without_a_slot) {
    dnd::Character c;
    c.spells.push_back({"Feather Fall", 1, true, false, "Fey Touched", "", 0, 0, false, "", 0, "", ""});
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"cast","index":0,"level":1})").valid); // no slots
    const auto r = dnd::applyPlayerAction(c, R"({"op":"cast","index":0,"level":1,"free":true})");
    CHECK(r.valid && r.castSpell == "Feather Fall" && r.castLevel == 1 && !r.changed);
}

TEST(limited_use_spells) {
    dnd::Character c;
    c.resources.push_back({"Fey Touched", 1, 0, false});
    c.spells.push_back({"Misty Step", 2, true, false, "Fey Touched", "", 0, 0, false, "Fey Touched", 0, "", ""});
    c.spells.push_back({"Hex", 1, true, false, "Fey Touched", "", 0, 0, false, "Fey Touched", 0, "", ""});
    c.spells.push_back({"Speak with Animals", 1, true, false, "Firbolg", "", 2, 0, true, "", 0, "", ""});
    // Own uses: two, back on a short rest.
    auto r = dnd::applyPlayerAction(c, R"({"op":"cast","index":2,"level":1,"free":true})");
    CHECK(r.valid && r.changed && c.spells[2].used == 1 && dnd::spellUsesLeft(c, c.spells[2]) == 1);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"cast","index":2,"level":1,"free":true})").valid);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"cast","index":2,"level":1,"free":true})").valid); // none left
    // A shared resource: one cast of either spell spends it for both.
    CHECK(dnd::applyPlayerAction(c, R"({"op":"cast","index":0,"level":2,"free":true})").valid);
    CHECK(c.resources[0].used == 1 && dnd::spellUsesLeft(c, c.spells[1]) == 0);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"cast","index":1,"level":1,"free":true})").valid);
    // Pips set the count; rests bring them back.
    CHECK(dnd::applyPlayerAction(c, R"({"op":"spellUses","index":2,"used":1})").valid && c.spells[2].used == 1);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"spellUses","index":0,"used":1})").valid); // no own uses
    dnd::shortRest(c);
    CHECK(c.spells[2].used == 0 && c.resources[0].used == 1);
    dnd::longRest(c);
    CHECK(c.resources[0].used == 0);
    // Saved with the character; spells without them keep the old file shape.
    c.spells[2].used = 1;
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->spells[2].uses == 2 && back->spells[2].used == 1 && back->spells[2].shortRest &&
          back->spells[0].resource == "Fey Touched");
    dnd::Character plain;
    plain.spells.push_back({"Shield", 1, true, false, "Wizard", "", 0, 0, false, "", 0, "", ""});
    CHECK(dnd::characterToJson(plain).find("\"uses\"") == std::string::npos);
    // The player's edit mode sets them.
    r = dnd::applyPlayerAction(
        plain, R"({"op":"edit","character":{"spells":[{"name":"Shield","level":1,"uses":1,"shortRest":true}]}})");
    CHECK(r.valid && plain.spells[0].uses == 1 && plain.spells[0].shortRest);
}

TEST(builder_submit_with_equipment) {
    dnd::Character c;
    c.buildState = "building";
    c.maxHp = 1;
    const auto r =
        dnd::applyPlayerAction(c, R"({"op":"buildSubmit","character":{"name":"Iri","maxHp":12,"armorClass":16,
        "attacks":[{"name":"Greatsword","toHit":"+5","damage":"2d6+3 slashing","range":"5 ft.","notes":""}],
        "items":[{"name":"Chain Mail","quantity":1,"weight":55,"equipped":true},{"name":"Torch","quantity":10,"weight":1}],
        "coins":[5,0,0,12,0]}})");
    CHECK(r.valid && c.buildState == "pending" && c.armorClass == 16 && c.maxHp == 12 && c.hp == 12);
    CHECK(c.items.size() == 2 && c.items[0].equipped && c.items[0].weight == 55 && c.items[1].quantity == 10);
    CHECK(c.coins[0] == 5 && c.coins[3] == 12 && c.attacks.size() == 1 && c.attacks[0].damage == "2d6+3 slashing");
}

TEST(active_effects) {
    dnd::Character c;
    c.armorClass = 15;
    c.speed = 30;
    c.attacks.push_back({"Longsword", "+5", "1d8+3 slashing", "", "", ""});
    CHECK(dnd::withEffects(c, "Longsword attack", "1d20+5") == "1d20+5"); // no effects: unchanged
    // Added from the page: Bless (concentration), a Ring of Protection, Haste.
    CHECK(
        dnd::applyPlayerAction(
            c,
            R"({"op":"addEffect","effect":{"name":"Bless","source":"Spell","attack":"+1d4","save":"1d4","concentration":true}})")
            .valid);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"addEffect","effect":{"name":"Ring","ac":1,"save":"+1"}})").valid);
    CHECK(
        dnd::applyPlayerAction(
            c,
            R"({"op":"addEffect","effect":{"name":"Haste","ac":2,"speedPercent":200,"advantage":"dex saves","until":"long"}})")
            .valid);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"addEffect","effect":{"ac":1}})").valid); // needs a name
    CHECK(c.effects.size() == 3 && dnd::effectiveArmorClass(c) == 18 && dnd::currentSpeed(c) == 60);
    CHECK(dnd::withEffects(c, "Longsword attack", "1d20+5") == "1d20+5+1d4");
    CHECK(dnd::withEffects(c, "Dexterity save", "1d20+2") == "2d20kh1+2+1d4+1");
    CHECK(dnd::withEffects(c, "Dexterity save (disadvantage)", "2d20kl1+2") == "1d20+2+1d4+1"); // they cancel
    CHECK(dnd::withEffects(c, "Wisdom save", "1d20") == "1d20+1d4+1");
    CHECK(dnd::withEffects(c, "Concentration (DC 10)", "1d20+2") == "1d20+2+1d4+1");
    CHECK(dnd::withEffects(c, "Athletics", "1d20+3") == "1d20+3");      // no check terms
    CHECK(dnd::withEffects(c, "Longsword damage", "1d8+3") == "1d8+3"); // no damage terms
    CHECK(dnd::withEffects(c, "Initiative", "1d20+2") == "1d20+2");
    // Saved with the character.
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->effects.size() == 3 && back->effects[0].concentration && back->effects[2].speedPercent == 200 &&
          back->effects[2].until == "long" && back->effects[1].ac == 1);
    // Concentrating on Bless: a new concentration spell ends it, and its effect.
    c.concentration = "Bless";
    CHECK(dnd::applyPlayerAction(c, R"({"op":"concentrate","name":"Hold Person"})").valid);
    CHECK(c.effects.size() == 2 && c.concentration == "Hold Person");
    CHECK(dnd::applyPlayerAction(c, R"({"op":"removeEffect","index":0})").valid && c.effects[0].name == "Haste");
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"removeEffect","index":5})").valid);
    dnd::shortRest(c);
    CHECK(c.effects.size() == 1);
    dnd::longRest(c);
    CHECK(c.effects.empty());
    // The sheet shows AC with effects.
    dnd::CharacterEffect faith;
    faith.name = "Shield of Faith";
    faith.ac = 2;
    c.effects.push_back(faith);
    CHECK(dnd::playerSheetJson(c, {}, {}).find("\"armorClassWithEffects\":17") != std::string::npos);
}

TEST(built_in_effects) {
    dnd::Character c;
    c.classes.push_back({"Barbarian", "", 9, 12});
    c.abilities[dnd::Int] = 16;
    const auto bless = dnd::builtInEffects(c, "bless");
    CHECK(bless.size() == 1 && bless[0].attack == "+1d4" && bless[0].concentration && bless[0].rounds == 10);
    const auto rage = dnd::builtInEffects(c, "Rages"); // a resource named after the feature
    CHECK(rage.size() == 1 && rage[0].damage == "+3" && rage[0].resist.find("slashing") != std::string::npos);
    CHECK(dnd::builtInEffects(c, "Enlarge/Reduce").size() == 2);
    CHECK(dnd::builtInEffects(c, "Fireball").empty());
    for (const auto& e : dnd::effectTable(c))
        if (e.name == "Bladesong") CHECK(e.ac == 3);
    // Applied, Bless adds to attacks; the sheet sends the table to the owner only.
    c.effects.push_back(bless[0]);
    CHECK(dnd::withEffects(c, "Spell attack", "1d20+5") == "1d20+5+1d4");
    CHECK(dnd::playerSheetJson(c, {}, {}).find("\"effectTable\":[{") != std::string::npos);
    CHECK(dnd::playerSheetJson(c, {}, {}, false).find("\"effectTable\":[]") != std::string::npos);
}

TEST(item_and_condition_effects) {
    dnd::Character c;
    c.armorClass = 14;
    c.speed = 30;
    c.abilities = {10, 14, 12, 10, 10, 10};
    // From 5etools fields: Ring of Protection, a belt that sets STR, armor by name.
    bool attune = false;
    const auto ring =
        dnd::itemEffect("Ring of Protection", R"({"bonusAc":"+1","bonusSavingThrow":"+1","reqAttune":true})", &attune);
    CHECK(ring && ring->ac == 1 && ring->save == "+1" && attune);
    const auto belt =
        dnd::itemEffect("Belt of Hill Giant Strength", R"({"ability":{"static":{"str":21}},"reqAttune":true})");
    CHECK(belt && belt->abilitySet[dnd::Str] == 21);
    const auto armor = dnd::itemEffect("+2 Chain Mail", "", &attune);
    CHECK(armor && armor->ac == 2 && !attune);
    CHECK(!dnd::itemEffect("+1 Longsword", "")); // the attack line has the weapon's bonus
    CHECK(!dnd::itemEffect("Bag of Holding", R"({"type":"W"})"));
    // On only while equipped, and attuned when it needs it.
    c.items.push_back({"Ring of Protection",
                       1,
                       0,
                       true,
                       false,
                       "",
                       0,
                       true,
                       ring,
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       0,
                       false,
                       "",
                       false,
                       0,
                       0,
                       "",
                       ""});
    c.items.push_back({"Belt of Hill Giant Strength",
                       1,
                       0,
                       true,
                       true,
                       "",
                       0,
                       true,
                       belt,
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       0,
                       false,
                       "",
                       false,
                       0,
                       0,
                       "",
                       ""});
    CHECK(dnd::effectiveArmorClass(c) == 14 && c.score(dnd::Str) == 21 && c.modifier(dnd::Str) == 5);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"item","index":0,"attuned":true})").valid);
    CHECK(dnd::effectiveArmorClass(c) == 15 && dnd::withEffects(c, "Wisdom save", "1d20") == "1d20+1");
    // The page sets and removes an item's effect.
    CHECK(dnd::applyPlayerAction(c, R"({"op":"itemEffect","index":1,"effect":null})").valid && !c.items[1].effect);
    CHECK(c.score(dnd::Str) == 10);
    CHECK(
        dnd::applyPlayerAction(
            c,
            R"({"op":"itemEffect","index":1,"effect":{"name":"Belt","abilitySet":[19,0,0,0,0,0]},"needsAttunement":false})")
            .valid);
    CHECK(c.score(dnd::Str) == 19);
    // Saved with the character.
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->items[0].effect && back->items[0].needsAttunement && back->items[0].effect->save == "+1" &&
          back->items[1].effect->abilitySet[0] == 19);
    // Conditions: Poisoned gives disadvantage on attacks and checks; Restrained stops movement.
    c.conditions = {"Poisoned"};
    CHECK(dnd::withEffects(c, "Athletics", "1d20+2") == "2d20kl1+2");
    CHECK(dnd::withEffects(c, "Athletics (advantage)", "2d20kh1+2") == "1d20+2");
    c.conditions = {"Restrained"};
    CHECK(dnd::currentSpeed(c) == 0 && dnd::withEffects(c, "Dexterity save", "1d20") == "2d20kl1+1");
    c.conditions.clear();
    c.exhaustion = 3; // 2014: disadvantage on attacks and saves from level 3
    CHECK(dnd::withEffects(c, "Strength save", "1d20") == "2d20kl1+1");
    c.edition = 2024;
    CHECK(dnd::withEffects(c, "Strength save", "1d20") == "1d20+1");
    // The page gets the conditions' effects and the item data offer.
    c.items.push_back({"Cloak of Protection",
                       1,
                       0,
                       false,
                       false,
                       "",
                       0,
                       false,
                       std::nullopt,
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       0,
                       false,
                       "",
                       false,
                       0,
                       0,
                       "",
                       ""});
    const std::string json =
        dnd::playerSheetJson(c, {}, {}, true, false, {}, false, false, {{"Cloak of Protection", {*ring, true}}});
    CHECK(json.find("\"Poisoned\":{") != std::string::npos && json.find("\"dataEffect\"") != std::string::npos &&
          json.find("\"dataNeedsAttunement\":true") != std::string::npos);
}

TEST(effect_durations) {
    dnd::Character c;
    c.concentration = "Bless";
    c.effects = dnd::builtInEffects(c, "Bless");    // 10 rounds, concentration
    auto aid = dnd::builtInEffects(c, "Aid");       // 8 hours
    auto shield = dnd::builtInEffects(c, "Shield"); // 1 round
    c.effects.push_back(aid[0]);
    c.effects.push_back(shield[0]);
    CHECK(dnd::passTime(c, 1) == std::vector<std::string>{"Shield"} && c.effects.size() == 2);
    // A minute later Bless runs out, and the concentration with it.
    CHECK(dnd::applyPlayerAction(c, R"({"op":"passTime","rounds":10})").valid);
    CHECK(c.effects.size() == 1 && c.effects[0].name == "Aid" && c.concentration.empty());
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"passTime","rounds":0})").valid);
    dnd::shortRest(c); // an hour
    CHECK(c.effects.size() == 1 && c.effects[0].rounds == 4800 - 10 - 1 - 600);
    dnd::longRest(c); // eight hours
    CHECK(c.effects.empty());
}

TEST(player_enters_initiative) {
    dnd::Character c;
    const auto r = dnd::applyPlayerAction(c, R"({"op":"initiative","value":17})");
    CHECK(r.valid && !r.changed && r.initiative && *r.initiative == 17);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"initiative","value":99})").valid);
}

TEST(player_moves_their_token) {
    dnd::Character c;
    const auto r = dnd::applyPlayerAction(c, R"({"op":"moveToken","col":4,"row":-2})");
    CHECK(r.valid && !r.changed && r.moveToken && r.moveToken->first == 4 && r.moveToken->second == -2);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"moveToken","col":4})").valid);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"moveToken","col":"x","row":1})").valid);
}

TEST(player_attack_at_a_target) {
    dnd::Character c;
    auto r = dnd::applyPlayerAction(c, R"({"op":"roll","formula":"1d20+5","label":"Longsword attack","target":3})");
    CHECK(r.valid && r.rollTarget == 3 && !r.rollDamage);
    r = dnd::applyPlayerAction(
        c,
        R"({"op":"roll","formula":"1d8+3","label":"Longsword damage","target":3,"damage":true,"damageType":"slashing"})");
    CHECK(r.valid && r.rollTarget == 3 && r.rollDamage && r.rollDamageType == "slashing");
    r = dnd::applyPlayerAction(c, R"({"op":"roll","formula":"1d20","label":"Stealth"})");
    CHECK(r.valid && r.rollTarget == 0);
}

TEST(companions_and_wild_shape_from_the_page) {
    dnd::Character c;
    c.classes.push_back({"Druid", "", 4, 8});
    c.hp = c.maxHp = 30;
    dnd::Companion owl;
    owl.name = "Owl";
    owl.maxHp = owl.hp = 3;
    c.companions.push_back(owl);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"companionHp","index":0,"hp":1,"tempHp":2})").valid);
    CHECK(c.companions[0].hp == 1 && c.companions[0].tempHp == 2);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"companionCondition","index":0,"name":"Prone","add":true})").valid &&
          c.companions[0].conditions.size() == 1);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"companionCondition","index":0,"name":"Prone","add":false})").valid &&
          c.companions[0].conditions.empty());
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"companionHp","index":3,"hp":1})").valid);
    // Wild Shape from the list the app sent; Revert.
    auto r = dnd::applyPlayerAction(
        c,
        R"({"op":"wildShape","form":{"name":"Wolf","armorClass":13,"maxHp":11,"hp":11,"speed":"40 ft.","physical":[12,15,12],"attacks":[{"name":"Bite","toHit":"+4","damage":"2d4+2 piercing"}]}})");
    CHECK(r.valid && c.wildShape && c.wildShape->ownHp && c.wildShape->attacks.size() == 1 && c.score(dnd::Dex) == 15);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"wildShape","end":true})").valid && !c.wildShape);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"wildShape","end":true})").valid);
    // A companion's roll skips the character's effects.
    CHECK(dnd::applyPlayerAction(c, R"({"op":"roll","formula":"1d20","label":"Owl: Talons attack","companion":true})")
              .rollWithoutEffects);
    // The sheet: companions for everyone, the beast list for the owner only.
    dnd::WildShape wolf;
    wolf.name = "Wolf";
    const std::string mine = dnd::playerSheetJson(c, {}, {}, true, false, {}, false, false, {}, {wolf});
    const std::string theirs = dnd::playerSheetJson(c, {}, {}, false, false, {}, false, false, {}, {wolf});
    CHECK(mine.find("\"wildShapes\":[{") != std::string::npos &&
          theirs.find("\"wildShapes\":[]") != std::string::npos &&
          theirs.find("\"companions\":[{") != std::string::npos);
}

TEST(player_sheet_journal) {
    dnd::Character c;
    c.name = "Icarus";
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"journalAdd","date":"2026-12-04","title":"","text":""})").valid);
    auto r =
        dnd::applyPlayerAction(c, R"({"op":"journalAdd","date":"2026-12-04","title":"Session 1","text":"We met."})");
    CHECK(r.valid && r.changed && c.journal.size() == 1 && c.journal[0].date == "2026-12-04");
    CHECK(dnd::applyPlayerAction(c, R"({"op":"journalEdit","index":0,"title":"Session one","text":"Hi"})").valid);
    CHECK(c.journal[0].title == "Session one" && c.journal[0].text == "Hi");
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->journal == c.journal);
    CHECK(dnd::playerSheetJson(c, {}, {}, true).find("Session one") != std::string::npos);
    CHECK(dnd::playerSheetJson(c, {}, {}, false).find("Session one") == std::string::npos);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"journalRemove","index":4})").valid);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"journalRemove","index":0})").valid && c.journal.empty());
}

TEST(player_sheet_quest_note) {
    dnd::Character c;
    auto r = dnd::applyPlayerAction(c, R"({"op":"questNote","quest":"The bridge","text":"Ask the ferryman"})");
    CHECK(r.valid && !r.changed && r.questTitle == "The bridge" && r.questNote == "Ask the ferryman");
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"questNote","quest":"The bridge","text":"  "})").valid);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"questNote","text":"x"})").valid);
}

TEST(player_sheet_hit_dice_heal_roll) {
    dnd::Character c;
    auto r = dnd::applyPlayerAction(c, R"j({"op":"roll","formula":"2d8+4","label":"Hit dice (Druid)","heal":true})j");
    CHECK(r.valid && r.rollHeals && r.rollWithoutEffects && r.rollFormula == "2d8+4");
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"roll","formula":"1d20"})").rollHeals);
}

TEST(player_sheet_spellbook_copy) {
    dnd::Character c;
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"prepare","name":"Shield","level":1,"prepared":false})").valid);
    auto r = dnd::applyPlayerAction(
        c, R"({"op":"prepare","name":"Shield","level":1,"source":"Wizard","prepared":false,"spellbook":true})");
    CHECK(r.valid && c.spells.size() == 1 && !c.spells[0].prepared && c.spells[0].source == "Wizard");
    CHECK(dnd::applyPlayerAction(c, R"({"op":"prepare","name":"Shield","prepared":true})").valid &&
          c.spells[0].prepared);
}

// Two top-level functions with one name: the later silently replaces the earlier (that broke the Spells tab).
TEST(player_page_has_no_duplicate_functions) {
    const std::string page = dnd::playerPageHtml();
    std::set<std::string> seen;
    std::string duplicates;
    for (std::size_t at = page.find("\nfunction "); at != std::string::npos; at = page.find("\nfunction ", at + 1)) {
        const std::size_t start = at + 10, end = page.find('(', start);
        const std::string name = page.substr(start, end - start);
        if (!seen.insert(name).second) duplicates += name + " ";
    }
    if (!duplicates.empty()) std::printf("duplicate page functions: %s\n", duplicates.c_str());
    CHECK(duplicates.empty());
}

TEST(player_sheet_spells_of_the_other_edition) {
    dnd::Character c;
    c.edition = 2024;
    CHECK(dnd::applyPlayerAction(c,
                                 R"({"op":"prepare","name":"Cure Wounds","level":1,"source":"Cleric","prepared":true})")
              .valid);
    // The 2014 ("Legacy") version too: a second spell, kept apart by its edition.
    CHECK(dnd::applyPlayerAction(
              c, R"({"op":"prepare","name":"Cure Wounds","level":1,"source":"Cleric","edition":2014,"prepared":true})")
              .valid);
    CHECK(c.spells.size() == 2 && c.spells[0].edition == 0 && c.spells[1].edition == 2014);
    CHECK(dnd::spellEdition(c, c.spells[0]) == 2024 && dnd::spellEdition(c, c.spells[1]) == 2014);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"removeSpell","name":"Cure Wounds","edition":2014})").valid);
    CHECK(c.spells.size() == 1 && c.spells[0].edition == 0);
    // It saves and loads.
    c.spells[0].edition = 2014;
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->spells.size() == 1 && back->spells[0].edition == 2014);
}

TEST(player_action_manage_custom) {
    dnd::Character c;
    const auto ok = [&](const char* body) { return dnd::applyPlayerAction(c, body).valid; };
    CHECK(ok(
        R"({"op":"addCustom","kind":"action","name":"Tail Swipe","activation":2,"text":"Knock a foe back.","uses":2,"shortRest":true})"));
    CHECK(c.features.size() == 1 && c.features[0].source == "Custom" &&
          dnd::activationOf(c.features[0].text) == dnd::Activation::BonusAction);
    CHECK(c.resources.size() == 1 && c.resources[0].max == 2 && c.resources[0].shortRest);
    CHECK(ok(
        R"({"op":"addCustom","kind":"attack","name":"Bite","toHit":"+5","damage":"1d6+3 piercing","range":"5 ft."})"));
    CHECK(c.attacks.size() == 1 && c.attacks[0].damage == "1d6+3 piercing");
    CHECK(ok(R"({"op":"addCustom","kind":"item","name":"Lucky Coin","quantity":1,"weight":0.1,"text":"Shiny."})"));
    CHECK(c.items.back().description == "Shiny." && c.items.back().weight > 0.09);
    CHECK(ok(R"({"op":"addCustom","kind":"spell","name":"Glitter Bolt","level":2,"text":"3d6 radiant."})"));
    CHECK(c.spells.back().prepared && c.spells.back().source == "Custom");
    CHECK(!ok(R"({"op":"addCustom","kind":"nope","name":"X"})") &&
          !ok(R"({"op":"addCustom","kind":"item","name":" "})"));
    c.features.push_back({"Rage", "Barbarian 1", ""});
    CHECK(!ok(R"({"op":"removeCustom","kind":"action","index":1})")); // not custom
    CHECK(ok(R"({"op":"removeCustom","kind":"action","index":0})") && c.resources.empty() && c.features.size() == 1);
    CHECK(ok(R"({"op":"removeCustom","kind":"attack","index":0})") && c.attacks.empty());
}

TEST(player_sheet_snapshots) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "dnd_snapshot_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "Characters");
    dnd::Character c;
    c.name = "Icarus";
    c.file = (dir / "Characters" / "Icarus.json").u8string();
    c.classes = {{"Wizard", "", 4, 6, 0}};
    c.maxHp = 24;
    CHECK(dnd::saveSnapshot(c, "Before level 5", "2026-12-05 21:40"));
    c.classes[0].level = 5;
    c.maxHp = 31;
    c.spells.push_back({"Fireball", 3, true, false, "Wizard", "", 0, 0, false, "", 0, "", ""});
    const auto list = dnd::listSnapshots(c);
    CHECK(list.size() == 1 && list[0].label == "Before level 5" && list[0].time == "2026-12-05 21:40");
    CHECK(list[0].changes.find("Wizard 4 -> 5") != std::string::npos &&
          list[0].changes.find("added the spell Fireball") != std::string::npos);
    // A level-up snapshot carries its class parts for level down, on the owner's page only.
    const auto before = nlohmann::json::parse(list[0].before);
    CHECK(before["level"] == 5 && before["maxHp"] == 24 && before["classes"][0]["level"] == 4 &&
          before["spells"].empty() && before.contains("slotsMax"));
    c.snapshots = list;
    CHECK(nlohmann::json::parse(dnd::playerSheetJson(c, {}, {}))["character"]["snapshots"][0]["before"]["level"] == 5);
    CHECK(
        !nlohmann::json::parse(dnd::playerSheetJson(c, {}, {}, false))["character"]["snapshots"][0].contains("before"));
    CHECK(dnd::saveSnapshot(c, "Before the dragon", "2026-12-05 21:50") && dnd::listSnapshots(c)[0].before.empty());
    const auto snap = dnd::loadSnapshot(list[0].file);
    c.playerToken = "tok";
    const dnd::Character back = dnd::restoredFromSnapshot(c, *snap);
    CHECK(back.classes[0].level == 4 && back.maxHp == 24 && back.playerToken == "tok" && back.file == c.file);
    const auto r = dnd::applyPlayerAction(c, R"({"op":"snapshot","label":"Before the dragon"})");
    CHECK(r.valid && !r.changed && r.snapshotLabel == "Before the dragon" && !r.snapshotManage);
    // Manage snapshots are flagged and counted since the last reimport (#359).
    CHECK(dnd::applyPlayerAction(c, R"({"op":"snapshot","label":"Before subclass","manage":true})").snapshotManage);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"snapshot","manage":"yes"})").snapshotManage);
    CHECK(dnd::saveSnapshot(c, "Before subclass", "2026-12-05 22:00", nullptr, true));
    c.snapshots = dnd::listSnapshots(c);
    CHECK(c.snapshots[0].manage && !c.snapshots[1].manage && dnd::manageChangesSinceImport(c) == 1);
    CHECK(dnd::saveSnapshot(c, "Before reimport", "2026-12-05 22:10"));
    CHECK(dnd::saveSnapshot(c, "Before level 6", "2026-12-05 22:20", nullptr, true));
    CHECK(dnd::saveSnapshot(c, "Before species", "2026-12-05 22:30", nullptr, true));
    c.snapshots = dnd::listSnapshots(c);
    CHECK(dnd::manageChangesSinceImport(c) == 2);
    CHECK(dnd::manageChangesWarning(2).find("undoes 2 Manage character changes") != std::string::npos &&
          dnd::manageChangesWarning(1).find("change (") != std::string::npos);
    fs::remove_all(dir);
}

TEST(player_action_look) {
    dnd::Character c;
    c.name = "Leif";
    CHECK(
        dnd::applyPlayerAction(c, R"({"op":"look","theme":"forest","accent":"#8cc56a","background":"#101010"})").valid);
    CHECK(c.lookTheme == "forest" && c.lookAccent == "#8cc56a" && c.lookBackground == "#101010");
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->lookTheme == "forest" && back->lookAccent == "#8cc56a" && back->lookBackground == "#101010");
    CHECK(dnd::playerSheetJson(c, {}, {}, true).find("\"look\":{") != std::string::npos);
    CHECK(dnd::applyPlayerAction(c, R"({"op":"look","theme":"","accent":"","background":""})").valid);
    CHECK(c.lookTheme.empty() && c.lookAccent.empty() && c.lookBackground.empty());
    CHECK(dnd::characterToJson(c).find("\"look\"") == std::string::npos);         // nothing set: not saved
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"look","theme":"forest"})").valid); // all three are sent
}

TEST(player_action_dice_color) {
    dnd::Character c;
    CHECK(dnd::applyPlayerAction(c, R"({"op":"diceColor","color":"#c0392b"})").valid && c.diceColor == "#c0392b");
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"diceColor","color":"red; x"})").valid);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->diceColor == "#c0392b");
}

TEST(player_action_details) {
    dnd::Character c;
    CHECK(dnd::applyPlayerAction(c, R"({"op":"details","field":"eyes","value":"Green"})").valid &&
          c.details.eyes == "Green");
    CHECK(dnd::applyPlayerAction(c, R"({"op":"details","field":"bonds","value":"My sister."})").valid);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"details","field":"playerToken","value":"x"})").valid);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->details.eyes == "Green" && back->details.bonds == "My sister.");
    // Others see the characteristics, not the personality.
    const std::string pub = dnd::playerSheetJson(c, {}, {}, false);
    CHECK(pub.find("Green") != std::string::npos && pub.find("My sister.") == std::string::npos);
    CHECK(dnd::playerSheetJson(c, {}, {}).find("My sister.") != std::string::npos);
}

TEST(player_sheet_origin_record) {
    // What the species and background gave: kept in the file, sent to the page, forgotten with null.
    dnd::Character c;
    CHECK(dnd::applyPlayerAction(c,
                                 R"({"op":"edit","character":{"origin":{"species":{"name":"Elf","bonus":{"dex":2}}}}})")
              .valid);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && nlohmann::json::parse(back->origin)["species"]["bonus"]["dex"] == 2);
    CHECK(nlohmann::json::parse(dnd::playerSheetJson(c, {}, {}))["character"]["origin"]["species"]["name"] == "Elf");
    CHECK(dnd::applyPlayerAction(c, R"({"op":"edit","character":{"origin":null}})").valid && c.origin.empty());
}

// #380: a refused action says why, and the app keeps the last few for the player's page for a minute.
TEST(player_action_refusals) {
    dnd::Character c;
    c.name = "Fern";
    c.classes.push_back({"Druid", "", 2, 8, 0});
    c.resources.push_back({"Wild Shape", 1, 1, true}); // no uses left
    const std::string wolf = R"({"op":"wildShape","form":{"name":"Wolf","armorClass":13,"maxHp":11,"hp":11}})";
    auto r = dnd::applyPlayerAction(c, wolf);
    CHECK(!r.valid && r.refusal == "no Wild Shape uses left" && !c.wildShape);
    r = dnd::applyPlayerAction(c, R"({"op":"wildShape","end":true})");
    CHECK(!r.valid && r.refusal == "you're not in Wild Shape");
    c.spells.push_back({});
    c.spells[0].name = "Thunderwave";
    c.spells[0].level = 1;
    r = dnd::applyPlayerAction(c, R"({"op":"cast","index":0,"level":1})"); // no slots at all
    CHECK(!r.valid && r.refusal == "no level 1 spell slot left");
    r = dnd::applyPlayerAction(c, R"({"op":"money","index":3,"amount":-5})");
    CHECK(!r.valid && r.refusal == "you don't have enough coins");
    // Anything else: the fallback.
    r = dnd::applyPlayerAction(c, R"({"op":"nonsense"})");
    CHECK(!r.valid && r.refusal == "it doesn't match your sheet any more");
    CHECK(dnd::applyPlayerAction(c, R"({"op":"temp","value":3})").refusal.empty());

    std::vector<dnd::PlayerRefusal> list;
    const long long t = 1'800'000'000'000;
    dnd::notePlayerRefusal(list, "wildShape", "no Wild Shape uses left", t);
    dnd::notePlayerRefusal(list, "cast", "no level 1 spell slot left", t); // same millisecond: ids still rise
    CHECK(list.size() == 2 && list[1].id == t + 1);
    const std::string fresh = dnd::playerRefusalsJson(list, t + 1000);
    CHECK(fresh.find(R"("op":"wildShape","reason":"no Wild Shape uses left")") != std::string::npos &&
          fresh.find("no level 1 spell slot left") != std::string::npos);
    CHECK(dnd::playerRefusalsJson(list, t + 61000) == "[]"); // a minute later they're gone
    for (int i = 0; i < 6; ++i) dnd::notePlayerRefusal(list, "op", "reason " + std::to_string(i), t + 2000 + i);
    CHECK(list.size() == 5 && list.back().reason == "reason 5" && list.front().reason == "reason 1");
}

TEST(player_sheet_requests_other_campaigns) {
    // A campaign that isn't open (#469): its players see their own party and feed, and no table or handout.
    dnd::PlayerSheetSite site;
    site.party.push_back({"open1", R"({"character":{"name":"Icarus"}})", R"({"character":{"name":"Icarus","p":1}})"});
    site.party.push_back({"", "", R"({"character":{"name":"Aurel"}})"});
    site.party.push_back({"old1", R"({"character":{"name":"Leif"}})", R"({"character":{"name":"Leif","p":1}})", "Old"});
    site.party.push_back(
        {"old2", R"({"character":{"name":"Oddvar"}})", R"({"character":{"name":"Oddvar","p":1}})", "Old"});
    site.viewJson = R"({"combat":true})";
    site.feedJson = R"([{"text":"open roll"}])";
    site.groupFeeds["Old"] = R"([{"text":"old roll"}])";
    site.handoutPath = "missing.png";
    std::vector<dnd::PlayerAction> actions;
    const std::string old =
        dnd::handlePlayerSiteRequest(request("GET", "/c/old1/live.json"), "abcd2345", site, actions).body;
    CHECK(old.find("Leif") != std::string::npos && old.find("Oddvar") != std::string::npos);
    CHECK(old.find("Icarus") == std::string::npos && old.find("Aurel") == std::string::npos);
    CHECK(old.find("old roll") != std::string::npos && old.find("open roll") == std::string::npos);
    CHECK(old.find("\"view\":{}") != std::string::npos);
    const std::string open =
        dnd::handlePlayerSiteRequest(request("GET", "/c/open1/live.json"), "abcd2345", site, actions).body;
    CHECK(open.find("Aurel") != std::string::npos && open.find("Leif") == std::string::npos);
    CHECK(open.find("open roll") != std::string::npos && open.find("\"combat\":true") != std::string::npos);
    const std::string shared =
        dnd::handlePlayerSiteRequest(request("GET", "/abcd2345/live.json"), "abcd2345", site, actions).body;
    CHECK(shared.find("Icarus") != std::string::npos && shared.find("Leif") == std::string::npos);
    CHECK(dnd::handlePlayerSiteRequest(request("GET", "/c/old1/handout"), "abcd2345", site, actions).status == 404);
    // Actions from another campaign's link still reach the app.
    dnd::handlePlayerSiteRequest(request("POST", "/c/old2/action", R"({"op":"damage","amount":1})"), "abcd2345", site,
                                 actions);
    CHECK(actions.size() == 1 && actions[0].token == "old2");
}

TEST(player_sheet_actions_versatile_and_spell_ability) {
    dnd::Character c;
    c.name = "Tenzin";
    c.classes = {{"Monk", "", 5, 8, 0}};
    c.abilities = {10, 18, 14, 10, 16, 8};
    c.spellcastingAbility = "wis";
    c.features = {{"Extra Attack", "Monk 5", "Attack twice."}};
    c.attacks = {{"Quarterstaff", "+7", "1d6+4 bludgeoning", "5 ft.", "Versatile", "1d8+4 bludgeoning"}};
    c.actions = {{"Patient Defense", "Class", "Spend 1 ki.", 2}};
    dnd::CharacterSpell sp;
    sp.name = "Feather Fall";
    sp.level = 1;
    sp.alwaysPrepared = true;
    sp.ability = "con";
    c.spells = {sp};
    const auto j = nlohmann::json::parse(dnd::playerSheetJson(c, {}, {}))["character"];
    CHECK(j["attacksPerAction"] == 2);
    CHECK(j["attacks"][0]["versatile"] == "1d8+4 bludgeoning");
    CHECK(j["actions"].size() == 1 && j["actions"][0]["name"] == "Patient Defense" &&
          j["actions"][0]["activation"] == 2);
    CHECK(j["spells"][0]["ability"] == "con" && j["spells"][0]["spellAttack"] == 5 && j["spells"][0]["spellDc"] == 13);
}
