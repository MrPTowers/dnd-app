#include "test_framework.h"

#include "core/fivetools.h"
#include "core/homebrew.h"
#include "core/reference.h"

TEST(homebrew_catalog_and_search) {
    const std::string meta = R"json({
        "Kobold Press; Tome of Beasts.json": {"n": ["Tome of Beasts"], "a": ["ToB"], "e": 0},
        "Someone; Spell Pack.json": {"n": ["Spell Pack "], "a": ["SP"], "e": 1}
    })json";
    const std::string props = R"json({
        "monster": {"creature/Kobold Press; Tome of Beasts.json": "creature"},
        "spell": {"spell/Someone; Spell Pack.json": "spell", "creature/Kobold Press; Tome of Beasts.json": "creature"},
        "adventure": {"adventure/X; Y.json": "adventure"}
    })json";
    const std::string times = R"json({"creature/Kobold Press; Tome of Beasts.json": {"a": 1, "m": 500}})json";
    const auto catalog = dnd::parseHomebrewCatalog(meta, props, times);
    CHECK(catalog.size() == 2); // the adventure has nothing the app uses
    CHECK(catalog[0].title == "Spell Pack" && catalog[0].edition2024 && catalog[0].author == "Someone");
    const auto& tob = catalog[1];
    CHECK(tob.title == "Tome of Beasts" && tob.author == "Kobold Press" && tob.modified == 500);
    CHECK(tob.kinds == std::vector<std::string>({"Monsters", "Spells"}) && tob.sources[0] == "ToB");
    CHECK(dnd::searchHomebrew(catalog, "kobold beasts", "").size() == 1);
    CHECK(dnd::searchHomebrew(catalog, "", "Spells").size() == 2);
    CHECK(dnd::searchHomebrew(catalog, "tob", "Monsters").size() == 1);
    CHECK(dnd::homebrewUrl("creature/Kobold Press; Tome of Beasts.json") ==
          "https://raw.githubusercontent.com/TheGiddyLimit/homebrew/master/creature/"
          "Kobold%20Press%3B%20Tome%20of%20Beasts.json");

    dnd::HomebrewManifest m;
    m.files.push_back({"creature/Kobold Press; Tome of Beasts.json",
                       "Tome of Beasts",
                       "Kobold Press",
                       {"Monsters"},
                       {{"ToB", "ToB", "Tome of Beasts"}},
                       400,
                       false});
    const auto round = dnd::parseHomebrewManifest(dnd::homebrewManifestJson(m));
    CHECK(round.files.size() == 1 && !round.files[0].enabled && round.files[0].sources[0].full == "Tome of Beasts");
    CHECK(dnd::homebrewUpdates(round, catalog) == std::vector<std::string>({tob.path}));

    const auto sources = dnd::homebrewSources(
        R"json({"_meta": {"sources": [{"json": "ToB", "abbreviation": "ToB", "full": "Tome of Beasts"}]}})json");
    CHECK(sources.size() == 1 && sources[0].id == "ToB");
    dnd::setHomebrewSources({{"ToB", "Tome of Beasts"}});
    CHECK(dnd::homebrewTitle("ToB") == "Tome of Beasts" && dnd::homebrewTitle("MM").empty());
    dnd::setHomebrewSources({});
}

namespace {
const char* kBrew = R"json({
  "_meta": {"sources": [{"json": "HBX", "abbreviation": "HBX", "full": "Brew X"}]},
  "monster": [{"name": "Ash Hound", "source": "HBX", "size": ["M"], "type": "beast", "ac": [13],
               "hp": {"average": 22, "formula": "4d8 + 4"}, "speed": {"walk": 40},
               "str": 14, "dex": 14, "con": 12, "int": 3, "wis": 12, "cha": 6, "cr": "1",
               "passive": 13}],
  "spell": [{"name": "Cinder Bolt", "source": "HBX", "level": 1, "school": "V",
             "time": [{"number": 1, "unit": "action"}], "range": {"type": "point", "distance": {"type": "feet", "amount": 60}},
             "components": {"v": true}, "duration": [{"type": "instant"}], "entries": ["Fire."],
             "classes": {"fromClassList": [{"name": "Wizard", "source": "PHB"}]}}],
  "item": [{"name": "Ember Ring", "source": "HBX", "rarity": "rare", "type": "RG", "entries": ["Warm."]}],
  "feat": [{"name": "Ashborn", "source": "HBX", "entries": ["You resist fire."]}],
  "subclass": [{"name": "Ash Knight", "shortName": "Ash", "source": "HBX", "className": "Fighter", "classSource": "PHB"}],
  "subclassFeature": [{"name": "Cinders", "source": "HBX", "className": "Fighter", "subclassShortName": "Ash",
                       "subclassSource": "HBX", "level": 3, "entries": ["Burn."]}]
})json";
} // namespace

TEST(homebrew_in_reference_and_data) {
    dnd::ReferenceData ref;
    dnd::addReferenceDocument(ref, kBrew);
    auto find = [&ref](const std::string& name) -> const dnd::RefEntry* {
        for (const auto& e : ref.entries)
            if (e.name == name) return &e;
        return nullptr;
    };
    const auto* spell = find("Cinder Bolt");
    CHECK(spell && spell->kind == dnd::RefKind::Spell && spell->source == "HBX");
    CHECK(spell && spell->filters.at("class") == "Wizard");
    CHECK(find("Ember Ring") && find("Ashborn"));
    const auto* sub = find("Fighter: Ash Knight");
    CHECK(sub && sub->kind == dnd::RefKind::Class && !sub->body.empty());

    const auto data = dnd::loadFiveToolsData("does/not/exist", {kBrew});
    CHECK(data.monsters.size() == 1 && data.monsters[0].name == "Ash Hound" && data.monsters[0].xp == 200);
    CHECK(data.spells.size() == 1 && data.spells[0].classes == std::vector<std::string>({"Wizard"}));
    CHECK(data.items && data.items->items.size() == 1 && data.items->items[0].rarity == "rare");
}

#include "core/world_homebrew.h"

TEST(world_homebrew_file) {
    std::string world;
    CHECK(dnd::worldFolderOfCampaign("Sagar/Campaigns/The Halting Problem", world) && world == "Sagar");
    CHECK(dnd::worldFolderOfCampaign("Campaigns/Test Run", world) && world.empty());
    CHECK(!dnd::worldFolderOfCampaign("Games/Test Run", world));
    CHECK(dnd::worldHomebrewPath("Sagar") == "Sagar/DnD Toolbox/Homebrew.json");
    CHECK(dnd::worldHomebrewPath("") == "DnD Toolbox/Homebrew.json");

    auto h = dnd::WorldHomebrew::fresh("Sagar");
    CHECK(h.sourceId() == "SagarHomebrew" && h.title() == "Sagar Homebrew" && h.abbreviation() == "SAGAR");
    CHECK(h.put("monster", {{"name", "Ash Wight"}, {"source", "MM"}, {"cr", "3"}}) == 0);
    CHECK(h.put("monster", {{"name", "ash wight"}, {"cr", "4"}}) == 0); // same name: replaced
    CHECK(h.entries("monster").size() == 1 && h.entries("monster")[0]["cr"] == "4");
    CHECK(h.entries("monster")[0]["source"] == "SagarHomebrew");
    CHECK(h.put("monster", {{"name", "Renamed"}}, 0) == 0 && h.find("monster", "Renamed") == 0);
    h.put("spell", {{"name", "Spark"}});
    CHECK(h.size() == 2 && h.entries("item").empty());
    h.rename("Sagar Bestiary", "SB");
    h.touch(100);

    std::string error;
    auto back = dnd::WorldHomebrew::parse(h.dump(), "Sagar", &error);
    CHECK(error.empty() && back.title() == "Sagar Bestiary" && back.abbreviation() == "SB" && back.size() == 2);
    CHECK(back.remove("spell", 0) && !back.remove("spell", 0) && back.size() == 1);
    // Data the app loads as homebrew: the source shows up.
    CHECK(dnd::homebrewSources(back.dump())[0].abbreviation == "SB");

    dnd::WorldHomebrew::parse("not json", "Sagar", &error);
    CHECK(!error.empty());

    const int n = back.import(R"({"_meta":{"sources":[{"json":"Other"}]},
        "item":[{"name":"Lantern of Sagar","source":"Other"}],
        "subclass":[{"name":"Path of Ash","source":"Other","className":"Barbarian","classSource":"PHB"}],
        "subclassFeature":[{"name":"Ashen","source":"Other","subclassSource":"Other","level":3}],
        "adventure":[{"name":"Skipped"}]})");
    CHECK(n == 3 && back.entries("item")[0]["source"] == "SagarHomebrew");
    CHECK(back.entries("subclass")[0]["classSource"] == "PHB"); // not theirs: kept
    CHECK(back.entries("subclassFeature")[0]["subclassSource"] == "SagarHomebrew");
    CHECK(back.import("{", &error) == -1);
}

TEST(world_homebrew_raw_entries) {
    const std::vector<std::string> brew = {R"({"spell":[{"name":"Spark","source":"X","level":0}]})"};
    CHECK(dnd::findRawEntry("/nonexistent", brew, "spell", "spark", "")["level"] == 0);
    CHECK(dnd::findRawEntry("/nonexistent", brew, "spell", "Spark", "Y").is_null());
    const std::string data = std::string(DND_TEST_FIXTURES) + "/5etools";
    CHECK(dnd::findRawEntry(data, {}, "spell", "Fireball", "TST").value("level", 0) == 3);
    CHECK(dnd::findRawEntry(data, {}, "item", "Potion of Healing", "XDMG").value("source", "") == "XDMG");
    CHECK(dnd::findRawEntry(data, {}, "spell", "Fireball", "PHB").is_null());
}

#include "core/monster_form.h"

TEST(monster_form_round_trip) {
    const nlohmann::json raw =
        R"j({"name":"Ash Wight","source":"X","size":["M"],"type":{"type":"undead","tags":["wight"]},
      "alignment":["N","E"],"ac":[{"ac":14,"from":["{@item studded leather armor|phb}"]}],"hp":{"average":45,"formula":"6d8 + 18"},
      "speed":{"walk":30,"fly":{"number":20,"condition":"(only in smoke)"}},"str":15,"dex":14,"con":16,"int":10,"wis":13,"cha":15,
      "senses":["darkvision 60 ft."],"passive":13,"languages":["Common"],"resist":[{"resist":["bludgeoning","piercing"],"note":"from nonmagical attacks","cond":true}],
      "cr":{"cr":"3","xp":700},"trait":[{"name":"Sunlight Sensitivity","entries":["Disadvantage in {@b sunlight}."]}],
      "spellcasting":[{"name":"Spellcasting","headerEntries":["It casts:"],"will":["{@spell fire bolt}"]}],
      "action":[{"name":"Ash Blade","entries":["{@atk mw} {@hit 4} to hit.","Second paragraph."]}]})j"_json;
    const auto form = dnd::monsterFormFromJson(raw);
    CHECK(form.has_value());
    CHECK(form->name == "Ash Wight" && form->armorClass == 14 && form->hitPoints == 45 && form->challenge == "3");
    CHECK(form->actions.size() == 1 && form->actions[0].second == "{@atk mw} {@hit 4} to hit. Second paragraph.");
    CHECK(form->traits.size() == 2); // the spellcasting block shows as a trait

    // Nothing changed: the raw comes back as it was.
    CHECK(dnd::monsterJsonFromForm(raw, *form, *form) == raw);

    // Changed fields only.
    auto edited = *form;
    edited.armorClass = 16;
    edited.challenge = "4";
    edited.stats[4] = 16; // WIS: passive follows
    auto out = dnd::monsterJsonFromForm(raw, *form, edited);
    CHECK(out["ac"][0]["ac"] == 16 && out["ac"][0].contains("from"));
    CHECK(out["cr"]["cr"] == "4" && out["cr"]["xp"] == 700);
    CHECK(out["wis"] == 16 && out["passive"] == 13); // 10 + WIS +3
    CHECK(out["speed"] == raw["speed"] && out["resist"] == raw["resist"] && out.contains("spellcasting"));

    // A feature edit rewrites the lists and drops the spellcasting block (its text is a trait now).
    edited.actions[0].second = "{@atk mw} {@hit 5} to hit.";
    out = dnd::monsterJsonFromForm(raw, *form, edited);
    CHECK(!out.contains("spellcasting") && out["trait"].size() == 2 &&
          out["action"][0]["entries"][0] == "{@atk mw} {@hit 5} to hit.");

    // A new monster gets every field.
    dnd::Statblock fresh;
    fresh.name = "Bog Imp";
    fresh.sizeType = "Small fiend (devil)";
    fresh.alignment = "lawful evil";
    fresh.speed = "20 ft., fly 40 ft. (hover)";
    fresh.senses = "darkvision 120 ft., passive Perception 11";
    fresh.languages = "Infernal, Common";
    fresh.resistances = "cold; fire";
    fresh.challenge = "1";
    fresh.actions = {{"Sting", "{@hit 5} to hit."}};
    out = dnd::monsterJsonFromForm(nlohmann::json::object(), dnd::Statblock{}, fresh);
    CHECK(out["size"][0] == "S" && out["type"]["type"] == "fiend" && out["type"]["tags"][0] == "devil");
    CHECK(out["alignment"] == nlohmann::json::array({"L", "E"}));
    CHECK(out["speed"]["walk"] == 20 && out["speed"]["fly"] == 40 && out["speed"]["canHover"] == true);
    CHECK(out["senses"] == nlohmann::json::array({"darkvision 120 ft."}) && out["passive"] == 11);
    CHECK(out["languages"].size() == 2 && out["resist"] == nlohmann::json::array({"cold", "fire"}));
    CHECK(out["cr"] == "1" && out["action"][0]["name"] == "Sting");
    // It reads back as the same form.
    const auto back = dnd::monsterFormFromJson(out);
    CHECK(back && back->name == "Bog Imp" && back->challenge == "1" && back->actions.size() == 1);
    CHECK(dnd::alignmentJson("unaligned") == nlohmann::json::array({"U"}));
    CHECK(dnd::alignmentJson("any non-good alignment")[0].contains("special"));
}

TEST(homebrew_magic_variants_expand) {
    const std::string base = R"({"baseitem":[
        {"name":"Longsword","source":"PHB","type":"M","weapon":true,"sword":true,"dmgType":"S","value":1500},
        {"name":"Rapier","source":"PHB","type":"M","weapon":true,"sword":true,"dmgType":"P"},
        {"name":"Club","source":"PHB","type":"M","weapon":true,"dmgType":"B"},
        {"name":"Plate Armor","source":"PHB","type":"HA","armor":true}]})";
    const std::string brew = R"({"magicvariant":[{"name":"Ashen Blade","type":"GV","requires":[{"sword":true}],
        "excludes":{"name":"Rapier"},"dndToolboxNoLoot":true,
        "inherits":{"nameSuffix":" of Ash","source":"SagarHomebrew","rarity":"rare","reqAttune":true,
                    "entries":["Deals extra {=dmgType} damage."]}}]})";
    const auto doc = nlohmann::json::parse(dnd::expandMagicVariants(base, brew));
    CHECK(doc["item"].size() == 1); // swords, but not the excluded rapier
    const auto& item = doc["item"][0];
    CHECK(item["name"] == "Longsword of Ash" && item["source"] == "SagarHomebrew" && item["rarity"] == "rare");
    CHECK(item["entries"][0] == "Deals extra slashing damage." && item["baseItem"] == "Longsword|PHB");
    CHECK(item["value"] == 1500 && item["dndToolboxNoLoot"] == true);
    std::string error;
    const auto parsed = dnd::parseItems(doc.dump(), error);
    CHECK(parsed && parsed->items.size() == 1 && !parsed->items[0].loot && parsed->items[0].attunement == "yes");
    // Plain items: on by default.
    const auto plain = dnd::parseItems(R"({"item":[{"name":"Rope","source":"X","rarity":"none"}]})", error);
    CHECK(plain && plain->items[0].loot);
    // The Reference shows each combination.
    dnd::ReferenceData data;
    data.baseItemsJson = base;
    dnd::addReferenceDocument(data, brew);
    CHECK(data.find(dnd::RefKind::Item, "Longsword of Ash") != nullptr);
}
