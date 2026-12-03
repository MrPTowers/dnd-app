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
    // No subclass yet: every subclass, up to the level it's chosen at.
    CHECK(m["subclasses"].size() == 2 && m["subclasses"][0]["features"].size() == 1);
    // Another class, for multiclassing: level 1 only.
    const auto& b = j["classes"][1];
    CHECK(b["name"] == "Brute" && b["hitDie"] == 12 && b["features"].size() == 1);
    CHECK(j["spells"]["2014|Mage"].size() == 2 && j["spells"]["2014|Mage"][1][1] == 3);
    CHECK(m["prepared"]["ability"] == "int" && m["prepared"]["half"] == false && b["prepared"].is_null());

    // With a subclass: only that one, in full.
    mage.classes[0].subclass = "Fire";
    j = nlohmann::json::parse(dnd::levelUpDataJson(data, {mage}));
    CHECK(j["classes"][0]["subclasses"].size() == 1 && j["classes"][0]["subclasses"][0]["features"].size() == 2);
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

    // A subclass with an exact name wins over one whose name it contains.
    dnd::Character mage;
    mage.edition = 2014;
    mage.classes = {{"Mage", "Fire School: Remastered", 6, 6, 0}};
    j = nlohmann::json::parse(dnd::levelUpDataJson(data, {mage}));
    CHECK(j["classes"][0]["subclasses"].size() == 1 && j["classes"][0]["subclasses"][0]["name"] == "Fire School");
    mage.classes[0].subclass = "Ice School";
    j = nlohmann::json::parse(dnd::levelUpDataJson(data, {mage}));
    CHECK(j["classes"][0]["subclasses"].size() == 1 && j["classes"][0]["subclasses"][0]["name"] == "Ice School");
}
