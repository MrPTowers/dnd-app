#include "test_framework.h"

#include "core/level_up.h"

#include <nlohmann/json.hpp>

namespace {

dnd::ReferenceData sampleData() {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "class":[{"name":"Mage","source":"HB","hd":{"faces":6},"preparedSpells":"<$level$> + <$int_mod$>"},{"name":"Brute","source":"HB","hd":{"faces":12}}],
      "classFeature":[
        {"name":"Spellcasting","className":"Mage","classSource":"HB","level":1,"source":"HB","entries":["You cast spells."]},
        {"name":"Arcane Tradition","className":"Mage","classSource":"HB","level":2,"source":"HB","entries":["Pick one."]},
        {"name":"Rage","className":"Brute","classSource":"HB","level":1,"source":"HB","entries":["Get angry."]},
        {"name":"Extra Attack","className":"Brute","classSource":"HB","level":5,"source":"HB","entries":["Twice."]}],
      "subclass":[{"name":"Fire School","shortName":"Fire","source":"HB","className":"Mage","classSource":"HB"},
                  {"name":"Ice School","shortName":"Ice","source":"HB","className":"Mage","classSource":"HB"}],
      "subclassFeature":[
        {"name":"Fire School","className":"Mage","classSource":"HB","subclassShortName":"Fire","subclassSource":"HB","level":2,"source":"HB","entries":["Hot."]},
        {"name":"Inferno","className":"Mage","classSource":"HB","subclassShortName":"Fire","subclassSource":"HB","level":6,"source":"HB","entries":["Hotter."]},
        {"name":"Ice School","className":"Mage","classSource":"HB","subclassShortName":"Ice","subclassSource":"HB","level":2,"source":"HB","entries":["Cold."]},
        {"name":"Glacier","className":"Mage","classSource":"HB","subclassShortName":"Ice","subclassSource":"HB","level":6,"source":"HB","entries":["Colder."]}],
      "spell":[{"name":"Spark","source":"HB","level":0,"school":"V","classes":{"fromClassList":[{"name":"Mage","source":"HB"}]}},
               {"name":"Blaze","source":"HB","level":3,"school":"V","classes":{"fromClassList":[{"name":"Mage","source":"HB"}]}}]})");
    return data;
}

} // namespace

TEST(level_up_data_for_the_party) {
    const auto data = sampleData();
    dnd::Character mage;
    mage.edition = 2014;
    mage.classes = {{"Mage", "", 1, 6, 0}};
    auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {mage}));
    CHECK(j["classes"].size() == 2);
    const auto& m = j["classes"][0];
    CHECK(m["name"] == "Mage" && m["hitDie"] == 6 && m["subclassLevel"] == 2 && m["features"].size() == 2);
    CHECK(m["features"][0]["name"] == "Spellcasting" && m["features"][0]["text"] == "You cast spells.");
    // No subclass yet: every subclass, in full.
    CHECK(m["subclasses"].size() == 2 && m["subclasses"][0]["features"].size() == 2);
    // Another class, for multiclassing: level 1 only.
    const auto& b = j["classes"][1];
    CHECK(b["name"] == "Brute" && b["hitDie"] == 12 && b["features"].size() == 1);
    CHECK(j["spells"]["2014|Mage"].size() == 2 && j["spells"]["2014|Mage"][1][1] == 3);
    CHECK(m["prepared"]["ability"] == "int" && m["prepared"]["half"] == false && b["prepared"].is_null());

    // With a subclass: still every subclass in full (Manage character can switch), one entry per class
    // even when two characters picked different subclasses.
    mage.classes[0].subclass = "Fire";
    dnd::Character other = mage;
    other.classes[0].subclass = "Ice";
    j = nlohmann::json::parse(dnd::levelUpDataJson(data, {mage, other}));
    CHECK(j["classes"].size() == 2 && j["classes"][0]["subclasses"].size() == 2 &&
          j["classes"][0]["subclasses"][0]["features"].size() == 2 &&
          j["classes"][0]["subclasses"][1]["features"].size() == 2);
    CHECK(dnd::levelUpSignature({mage}) != dnd::levelUpSignature({}));
}

TEST(level_up_data_homebrew_fallbacks) {
    const auto data = sampleData();
    dnd::Character brute;
    brute.edition = 2014;
    brute.classes = {{"Brute", "", 3, 12, 0}};
    auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {brute}));
    // No Brute spell list: every spell of the edition is there for the page to fall back on.
    CHECK(!j["spells"].contains("2014|Brute") || j["spells"]["2014|Brute"].empty());
    CHECK(j["spells"]["2014|*"].size() == 2);
}

TEST(level_up_class_edition_from_the_field) {
    // Two Artificers, as in 5etools: TCE (classic, a formula) and EFA (one, a table). A 2014
    // character must get TCE, a 2024 character EFA, though neither is a 2024 core book.
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "class":[{"name":"Artificer","source":"EFA","edition":"one","hd":{"faces":8},"preparedSpellsProgression":[2,3,4]},
               {"name":"Artificer","source":"TCE","edition":"classic","hd":{"faces":8},"preparedSpells":"<$level$> / 2 + <$int_mod$>"}],
      "subclass":[{"name":"Alchemist","shortName":"Alchemist","source":"TCE","className":"Artificer","classSource":"EFA","edition":"classic"},
                  {"name":"Cartographer","shortName":"Cartographer","source":"FRHoF","className":"Artificer","classSource":"EFA","edition":"one"}],
      "subclassFeature":[
        {"name":"Alchemist","className":"Artificer","classSource":"EFA","subclassShortName":"Alchemist","subclassSource":"TCE","level":1,"source":"TCE","entries":["Old."]},
        {"name":"Cartographer","className":"Artificer","classSource":"EFA","subclassShortName":"Cartographer","subclassSource":"FRHoF","level":3,"source":"FRHoF","entries":["New."]}]})");
    dnd::Character c;
    c.edition = 2014;
    c.classes = {{"Artificer", "", 1, 8, 0}};
    auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {c}));
    CHECK(j["classes"].size() == 1);
    const auto& old = j["classes"][0];
    CHECK(old["source"] == "TCE" && old["edition"] == 2014);
    CHECK(old["prepared"]["ability"] == "int" && old["prepared"]["half"] == true);

    c.edition = 2024;
    j = nlohmann::json::parse(dnd::levelUpDataJson(data, {c}));
    const auto& modern = j["classes"][0];
    CHECK(modern["source"] == "EFA" && modern["edition"] == 2024);
    CHECK(modern["prepared"]["table"].size() == 3 && modern["prepared"]["table"][0] == 2);
    // The subclass level comes from this edition's subclasses only (FRHoF, marked "one"): 3, not 1.
    CHECK(modern["subclassLevel"] == 3);
}

TEST(level_up_data_tables_progressions_and_feats) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "class":[{"name":"Brute","source":"HB","hd":{"faces":12},"cantripProgression":[0,0,1],"spellsKnownProgression":[2,3,4],
                "classTableGroups":[{"colLabels":["{@filter Rages|classes|x=1}","Rage Damage","Notes"],
                                     "rows":[[2,{"type":"bonus","value":2},"{@i x}"],[2,{"type":"bonus","value":2},"y"],["Unlimited",{"type":"bonus","value":2},"z"]]}]}],
      "feat":[{"name":"Tough","source":"HB","category":"G","entries":["More HP."]},
              {"name":"Keen Mind","source":"HB","category":"G","prerequisite":[{"level":4,"ability":[{"int":13}]}],"ability":[{"int":1}],"entries":["Smart."]},
              {"name":"Ability Score Improvement","source":"HB","category":"G","entries":["x"]}]})");
    dnd::Character c;
    c.edition = 2014;
    c.classes = {{"Brute", "", 2, 12, 0}};
    const auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {c}));
    const auto& k = j["classes"][0];
    CHECK(k["tables"]["Rages"] == nlohmann::json::array({2, 2, 0}) && k["tables"]["Rage Damage"][0] == 2);
    CHECK(!k["tables"].contains("Notes"));
    CHECK(k["cantrips"][2] == 1 && k["known"][1] == 3);
    const auto& feats = j["feats"]["2014"];
    CHECK(feats.size() == 2); // not the Ability Score Improvement feat
    bool keen = false;
    for (const auto& f : feats)
        if (f["name"] == "Keen Mind")
            keen = f["pre"]["level"] == 4 && f["pre"]["ability"][0]["int"] == 13 && f["ability"][0]["int"] == 1;
    CHECK(keen);
}

TEST(level_up_workshop_subclass_and_resources) {
    auto data = sampleData();
    // A world's own subclass for a class from another file, with limited uses and spellcasting.
    dnd::addReferenceDocument(data, R"j({
      "subclass":[{"name":"Ember Path","shortName":"Ember","source":"WB","className":"Brute","classSource":"HB",
                   "casterProgression":"1/3","spellcastingAbility":"int"}],
      "subclassFeature":[{"name":"Ember Spark","className":"Brute","classSource":"HB","subclassShortName":"Ember",
                          "subclassSource":"WB","level":3,"source":"WB","entries":["Sparks."],
                          "dndToolboxResource":{"name":"Ember Points","uses":{"3":2,"6":3},"rest":"short"}}]})j");
    dnd::Character brute;
    brute.edition = 2014;
    brute.classes = {{"Brute", "Ember Path", 3, 12, 0}};
    const auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {brute}));
    const nlohmann::json* b = nullptr;
    for (const auto& k : j["classes"])
        if (k["name"] == "Brute") b = &k;
    CHECK(b != nullptr);
    if (!b) return;
    CHECK((*b)["subclasses"].size() == 1);
    const auto& sub = (*b)["subclasses"][0];
    CHECK(sub["name"] == "Ember Path" && sub["source"] == "WB" && sub["caster"] == "third");
    CHECK(sub["features"].size() == 1 && sub["features"][0]["resource"]["name"] == "Ember Points");
    CHECK(sub["features"][0]["text"].get<std::string>().find("Ember Points:") != std::string::npos);
    CHECK((*b)["caster"].get<std::string>().empty());
}

TEST(builder_data_while_a_slot_is_built) {
    dnd::ReferenceData data = sampleData();
    dnd::addReferenceDocument(data, R"({
      "race":[{"name":"Elf","source":"HB","size":["M"],"speed":30,"ability":[{"dex":2}],"entries":["Pointy ears."]}],
      "subrace":[{"name":"High","source":"HB","raceName":"Elf","raceSource":"HB","ability":[{"int":1}],"entries":["Smart."]}],
      "background":[{"name":"Sage","source":"HB","skillProficiencies":[{"arcana":true,"history":true}],"entries":["Books."]}],
      "optionalfeature":[{"name":"Archery","source":"HB","featureType":["FS:F"],"entries":["+2 to ranged attacks."]}]})");
    dnd::Character slot;
    slot.edition = 2014;
    // No slot being built: optional features, species and backgrounds (Manage character), no gear.
    const auto plain = nlohmann::json::parse(dnd::levelUpDataJson(data, {slot}));
    CHECK(plain["builder"]["optional"][0]["name"] == "Archery" && plain["builder"]["species"]["2014"].size() == 2 &&
          !plain["builder"].contains("items"));
    CHECK(nlohmann::json::parse(dnd::levelUpDataJson(data, {})).count("builder") == 0);
    slot.buildState = "building";
    CHECK(dnd::levelUpSignature({slot}).find("build|2014") != std::string::npos);
    const auto all = nlohmann::json::parse(dnd::levelUpDataJson(data, {slot}, {"HB"}));
    const auto& b = all["builder"];
    CHECK(b["worldSources"][0] == "HB" && b["optional"][0]["name"] == "Archery" &&
          b["optional"][0]["types"][0] == "FS:F");
    const auto& species = b["species"]["2014"];
    CHECK(species.size() == 2 && species[0]["name"] == "Elf" && species[0]["raw"]["ability"][0]["dex"] == 2 &&
          species[0]["homebrew"] == true);
    // The subrace names its species and keeps only its own text; its raw has the species' too.
    CHECK(species[1]["parent"] == "Elf" && species[1]["raw"]["_parent"]["ability"][0]["dex"] == 2 &&
          species[1]["raw"]["_parentSource"] == "HB" &&
          species[1]["text"].get<std::string>().find("Pointy") == std::string::npos);
    CHECK(b["backgrounds"]["2014"][0]["raw"]["skillProficiencies"][0]["arcana"] == true);
    // Classes carry their starting fields for the class step.
    CHECK(all["classes"][0].contains("start") && all["classes"][0]["homebrew"] == true);
    // Served apart: levelup.json without it, builder.json with it.
    auto [levelUp, builder] =
        dnd::splitBuilderData(std::make_shared<const std::string>(dnd::levelUpDataJson(data, {slot})));
    CHECK(levelUp && builder && levelUp->find("\"builder\"") == std::string::npos &&
          nlohmann::json::parse(*builder)["species"]["2014"].size() == 2);
    auto none = dnd::splitBuilderData(std::make_shared<const std::string>(dnd::levelUpDataJson(data, {})));
    CHECK(none.first && !none.second);
}

TEST(level_up_marks_optional_class_features) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "class":[{"name":"Scout","source":"HB","hd":{"faces":10}}],
      "classFeature":[
        {"name":"Favored Enemy","className":"Scout","classSource":"HB","level":1,"source":"HB","entries":["Foes."]},
        {"name":"Favored Foe","className":"Scout","classSource":"HB","level":1,"source":"HB","isClassFeatureVariant":true,"entries":["Instead."]}]})");
    dnd::Character c;
    c.classes.push_back({"Scout", "", 1, 10, 0});
    const auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {c}));
    bool plain = false, optional = false;
    for (const auto& f : j["classes"][0]["features"]) {
        if (f["name"] == "Favored Enemy") plain = !f.contains("optional");
        if (f["name"] == "Favored Foe") optional = f.value("optional", false);
    }
    CHECK(plain && optional);
}

TEST(builder_draft_class_in_full) {
    const dnd::ReferenceData data = sampleData();
    dnd::Character slot;
    slot.buildState = "building";
    slot.buildDraft = R"({"class":"Brute|HB","picks":{}})";
    // The picked class comes with all its levels (Extra Attack at 5), not only level 1.
    CHECK(dnd::levelUpSignature({slot}).find("brute") != std::string::npos);
    const auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {slot}));
    bool extra = false;
    for (const auto& k : j["classes"])
        if (k["name"] == "Brute")
            for (const auto& f : k["features"]) extra |= f["name"] == "Extra Attack";
    CHECK(extra);
}

TEST(manage_spells_lists_both_editions_and_details) {
    const auto data = sampleData();
    dnd::Character mage;
    mage.edition = 2014;
    mage.classes = {{"Mage", "", 3, 6, 0}};
    mage.abilities[3] = 16; // INT +3
    const auto all = std::make_shared<const std::string>(dnd::levelUpDataJson(data, {mage}));
    auto j = nlohmann::json::parse(*all);
    // Both editions' lists, each spell with its Legacy flag (homebrew counts as 2014 here).
    CHECK(j["spells"].contains("2014|Mage") && j["spells"].contains("2024|Mage"));
    CHECK(j["spells"]["2014|Mage"][0].size() == 3 && j["spells"]["2014|Mage"][0][2] == 1);
    CHECK(j.contains("spellInfo") && j["spellInfo"].contains("2014|Spark"));
    const auto [rest, info] = dnd::splitSpellInfo(all);
    CHECK(info && rest && rest->find("spellInfo") == std::string::npos);
    CHECK(nlohmann::json::parse(*info).contains("2014|Blaze"));
    const auto spells = dnd::classSpells(data, "Mage", 2014);
    CHECK(spells.size() == 2 && spells[1].name == "Blaze" && spells[1].level == 3 && spells[1].edition == 2014);
    CHECK(dnd::classSpellLimit(data, mage, mage.classes[0]) == 6); // level 3 + INT 3
}

TEST(level_up_subclass_spells_always_prepared) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "class":[{"name":"Mage","source":"HB","hd":{"faces":6}}],
      "subclass":[{"name":"Fire School","shortName":"Fire","source":"HB","className":"Mage","classSource":"HB",
                   "additionalSpells":[{"prepared":{"3":["spark|hb"],"5":["blaze#c"]}}]}],
      "subclassFeature":[{"name":"Fire School","className":"Mage","classSource":"HB","subclassShortName":"Fire","subclassSource":"HB","level":3,"source":"HB","entries":["Hot."]}],
      "spell":[{"name":"Spark","source":"HB","level":1,"school":"V"},{"name":"Blaze","source":"HB","level":3,"school":"V"}]})");
    dnd::Character c;
    c.edition = 2014;
    c.classes = {{"Mage", "Fire", 4, 6, 0}};
    auto spells = dnd::subclassSpells(data, c);
    CHECK(spells.size() == 1 && spells[0].name == "Spark" && spells[0].alwaysPrepared && spells[0].prepared &&
          spells[0].level == 1 && spells[0].source == "Mage");
    c.classes[0].level = 5;
    CHECK(dnd::subclassSpells(data, c).size() == 2);
    c.classes[0].subclass = "Fire School"; // the full name works too
    CHECK(dnd::subclassSpells(data, c).size() == 2);
    c.classes[0].subclass.clear();
    CHECK(dnd::subclassSpells(data, c).empty());
}

TEST(level_up_subclass_picks_and_spells_for_manage) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "class":[{"name":"Warrior","source":"HB","hd":{"faces":10}}],
      "subclass":[{"name":"Tactician","shortName":"Tactician","source":"HB","className":"Warrior","classSource":"HB",
                   "optionalfeatureProgression":[{"name":"Maneuvers","featureType":["MV:B"],"progression":{"3":3,"7":2}}],
                   "additionalSpells":[{"prepared":{"3":["spark|hb"]}}]}],
      "subclassFeature":[{"name":"Tactician","className":"Warrior","classSource":"HB","subclassShortName":"Tactician","subclassSource":"HB","level":3,"source":"HB","entries":["Plans."]}],
      "spell":[{"name":"Spark","source":"HB","level":1,"school":"V"}]})");
    dnd::Character c;
    c.classes = {{"Warrior", "", 3, 10, 0}};
    const auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {c}));
    const auto& sub = j["classes"][0]["subclasses"][0];
    CHECK(sub["options"][0]["name"] == "Maneuvers" && sub["options"][0]["progression"]["3"] == 3);
    CHECK(sub["spells"].size() == 1 && sub["spells"][0]["name"] == "Spark" && sub["spells"][0]["level"] == 3);
}

TEST(level_up_relisted_subclass_keeps_its_class_features) {
    // 5etools lists a 2014 subclass under the 2024 class too, with features of its own (classSource XPHB):
    // each class gets only its own copy, not both.
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "class":[{"name":"Cleric","source":"PHB","hd":{"faces":8}}],
      "subclass":[{"name":"Light Domain","shortName":"Light","source":"PHB","className":"Cleric","classSource":"PHB"}],
      "subclassFeature":[
        {"name":"Warding Flare","className":"Cleric","classSource":"PHB","subclassShortName":"Light","subclassSource":"PHB","level":1,"source":"PHB","entries":["Flare."]},
        {"name":"Light Domain","className":"Cleric","classSource":"XPHB","subclassShortName":"Light","subclassSource":"PHB","level":3,"source":"PHB","entries":["Again."]}]})");
    dnd::Character c;
    c.edition = 2014;
    c.classes = {{"Cleric", "Light Domain", 5, 8, 0}};
    const auto j = nlohmann::json::parse(dnd::levelUpDataJson(data, {c}));
    const auto& f = j["classes"][0]["subclasses"][0]["features"];
    CHECK(f.size() == 1 && f[0]["name"] == "Warding Flare");
}
