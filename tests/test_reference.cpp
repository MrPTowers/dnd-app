#include "test_framework.h"

#include "core/effect_table.h"
#include "core/reference.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>

TEST(reference_entry_nodes) {
    const auto nodes = dnd::parseEntryNodes(R"json([
        "Plain paragraph with {@spell fireball}.",
        {"type": "entries", "name": "Section", "entries": ["Inside.", {"type": "list", "items": [
            "first", {"type": "item", "name": "Named.", "entry": "second"}]}]},
        {"type": "table", "caption": "Surge", "colLabels": ["{@dice d8}", "Effect"],
         "rows": [[{"type": "cell", "roll": {"min": 1, "max": 4}}, "Fire"], ["5–7", "Ice"], ["8", "Nothing"]]},
        {"type": "inset", "name": "Note", "entries": ["Boxed."]},
        {"type": "quote", "entries": ["Words."], "by": "Elminster"},
        {"type": "entries", "entries": ["Unnamed group is inlined."]},
        {"type": "image", "href": {}},
        {"type": "abilityDc", "name": "Spell", "attributes": ["int"]}
    ])json");
    CHECK(nodes.size() == 7);
    if (nodes.size() != 7) return;
    CHECK(nodes[0].kind == dnd::EntryNode::Kind::Paragraph &&
          nodes[0].text.find("{@spell fireball}") != std::string::npos);
    CHECK(nodes[1].kind == dnd::EntryNode::Kind::Section && nodes[1].name == "Section" &&
          nodes[1].children.size() == 2);
    const auto& list = nodes[1].children[1];
    CHECK(list.kind == dnd::EntryNode::Kind::List && list.children.size() == 2 &&
          list.children[1].text == "{@b Named.} second");
    const auto& table = nodes[2];
    CHECK(table.kind == dnd::EntryNode::Kind::Table && table.rows.size() == 3 && table.rows[0][0] == "1-4");
    CHECK(dnd::tableDie(table) == 8);
    CHECK(dnd::tableRowForRoll(table, 3) == 0 && dnd::tableRowForRoll(table, 6) == 1 &&
          dnd::tableRowForRoll(table, 8) == 2);
    CHECK(nodes[3].kind == dnd::EntryNode::Kind::Inset && nodes[3].name == "Note");
    CHECK(nodes[4].kind == dnd::EntryNode::Kind::Quote && nodes[4].text == "Elminster");
    CHECK(nodes[5].text == "Unnamed group is inlined.");
    CHECK(nodes[6].text.find("Intelligence") != std::string::npos);
    CHECK(dnd::refKindForTag("creature") == dnd::RefKind::Monster && !dnd::refKindForTag("damage"));
}

TEST(reference_search_and_note) {
    dnd::ReferenceData data;
    auto add = [&](dnd::RefKind kind, const char* name, const char* source, bool reprinted, const char* level) {
        dnd::RefEntry e;
        e.kind = kind;
        e.name = name;
        e.source = source;
        e.reprinted = reprinted;
        e.filters["level"] = level;
        e.filters["class"] = "Sorcerer, Wizard";
        data.entries.push_back(e);
    };
    add(dnd::RefKind::Spell, "Fireball", "PHB", true, "3");
    add(dnd::RefKind::Spell, "Fireball", "XPHB", false, "3");
    add(dnd::RefKind::Spell, "Fire Bolt", "PHB", false, "Cantrip");
    CHECK(dnd::searchReference(data, dnd::RefKind::Spell, "fire", 0, {}, {}).size() == 3);
    CHECK(dnd::searchReference(data, dnd::RefKind::Spell, "fire", 2014, {}, {}).size() == 2);
    CHECK(dnd::searchReference(data, dnd::RefKind::Spell, "fire", 2024, {}, {}).size() == 2); // reprinted PHB hidden
    CHECK(dnd::searchReference(data, dnd::RefKind::Spell, "", 0, {"XPHB"}, {}).size() == 1);
    CHECK(dnd::searchReference(data, dnd::RefKind::Spell, "", 0, {}, {{"level", "3"}, {"class", "wizard"}}).size() ==
          2);
    CHECK(dnd::searchReference(data, dnd::RefKind::Item, "", 0, {}, {}).empty());
    CHECK(data.find(dnd::RefKind::Spell, "fireball", "", true)->source == "XPHB");
    CHECK(data.find(dnd::RefKind::Spell, "fireball", "", false)->source == "PHB");
    CHECK(data.find(dnd::RefKind::Spell, "fireball", "phb", true)->source == "PHB");

    dnd::RefEntry e = data.entries[1];
    e.subtitle = "3rd-level evocation";
    e.facts = {{"Range", "150 feet"}};
    e.body = dnd::parseEntryNodes(R"json(["Deals {@damage 8d6} fire damage.",
        {"type": "table", "colLabels": ["d4", "Color"], "rows": [["1", "Red"], ["2-4", "Blue"]]}])json");
    const std::string note = dnd::referenceNoteText(e);
    CHECK(note.find("  - spell") != std::string::npos && note.find("# Fireball") != std::string::npos);
    CHECK(note.find("**Range:** 150 feet") != std::string::npos &&
          note.find("Deals 8d6 fire damage.") != std::string::npos);
    CHECK(note.find("| d4 | Color |") != std::string::npos && note.find("| 2-4 | Blue |") != std::string::npos);
}

TEST(reference_quick_reference_sections) {
    namespace fs = std::filesystem;
    const fs::path dir = "test_reference_data";
    fs::remove_all(dir);
    fs::create_directories(dir / "generated");
    std::ofstream(dir / "generated/bookref-quick.json") << R"json({
        "reference": {"bookref-quick": {"contents": [{"name": "Combat"}, {"name": "Adventuring"}]}},
        "data": {"bookref-quick": [
            {"type": "entries", "entries": [{"type": "section", "name": "Cover", "source": "PHB", "page": 196,
                                              "entries": ["Half cover: +2 AC."]}]},
            {"type": "entries", "entries": [{"type": "section", "name": "Travel Pace", "entries": ["Fast, normal, slow."]}]}]}})json";
    std::ofstream(dir / "variantrules.json") << R"json({"variantrule": [
        {"name": "Cover", "source": "XPHB", "ruleType": "C", "entries": ["2024 cover."]},
        {"name": "Flanking", "source": "DMG", "ruleType": "O", "entries": ["Optional."]}]})json";
    const auto data = dnd::loadReference(dir.string());
    const auto quick = dnd::searchReference(data, dnd::RefKind::QuickRef, "", 0, {}, {});
    CHECK(quick.size() == 3); // two 2014 topics + the 2024 core rule (optional rules aren't in the quick reference)
    const auto* cover = data.find(dnd::RefKind::QuickRef, "Cover", "PHB");
    CHECK(cover && cover->section == "Combat" && cover->sectionOrder == 1 && cover->edition() == 2014);
    const auto* travel = data.find(dnd::RefKind::QuickRef, "Travel Pace");
    CHECK(travel && travel->section == "Adventuring" && travel->source == "PHB" && travel->sectionOrder == 2);
    const auto* modern = data.find(dnd::RefKind::QuickRef, "Cover", "XPHB");
    CHECK(modern && modern->section == "2024 Rules Glossary" && modern->sectionOrder > 2);
    CHECK(dnd::searchReference(data, dnd::RefKind::QuickRef, "", 2014, {}, {}).size() == 2);
    CHECK(dnd::refKindForTag("quickref") == dnd::RefKind::QuickRef);
    fs::remove_all(dir);
}

TEST(reference_edition_field) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "background":[{"name":"Sailor","source":"EFA","edition":"one"},{"name":"Sailor","source":"HB"},
                    {"name":"Squire","source":"XPHB","edition":"classic"}]})");
    const auto* modern = data.find(dnd::RefKind::Background, "Sailor", "", true);
    const auto* classic = data.find(dnd::RefKind::Background, "Sailor", "", false);
    CHECK(modern && modern->source == "EFA" && modern->edition() == 2024);
    CHECK(classic && classic->source == "HB" && classic->edition() == 2014);
    const auto* squire = data.find(dnd::RefKind::Background, "Squire");
    CHECK(squire && squire->edition() == 2014); // the field wins over the 2024 book
    // The 2014 filter hides entries marked "one", even from books outside the 2024 core.
    const auto old = dnd::searchReference(data, dnd::RefKind::Background, "", 2014, {}, {});
    CHECK(old.size() == 2 && old[0]->source == "HB" && old[1]->name == "Squire");
    CHECK(dnd::referenceNoteText(*modern).find("edition: 2024") != std::string::npos);
}

TEST(reference_feat_prerequisite_and_increase) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"j({"feat":[{"name":"Ember Heart","source":"HB","category":"G",
      "prerequisite":[{"level":4,"ability":[{"str":13},{"con":13}],"race":[{"name":"dwarf"}],"feat":["alert|xphb"],
                       "other":"A fire spirit's blessing"}],
      "ability":[{"choose":{"from":["str","con"],"amount":1},"max":30}],"entries":["Hot blood."]}]})j");
    const auto* feat = data.find(dnd::RefKind::Feat, "Ember Heart");
    CHECK(feat != nullptr);
    if (!feat) return;
    std::string pre, asi;
    for (const auto& [k, v] : feat->facts) {
        if (k == "Prerequisite") pre = v;
        if (k == "Ability Score Increase") asi = v;
    }
    CHECK(pre == "Level 4, Strength or Constitution 13+, Dwarf, Alert feat, A fire spirit's blessing");
    CHECK(asi == "+1 Strength or Constitution (up to 30)");
}

TEST(reference_facet_filters_and_tags) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({
      "spell":[
        {"name":"Fireball","source":"PHB","level":3,"school":"V","components":{"v":true,"s":true,"m":"bat guano"},
         "duration":[{"type":"instant"}],"damageInflict":["fire"],"classes":{"fromClassList":[{"name":"Wizard"},{"name":"Sorcerer"}]}},
        {"name":"Hold Person","source":"PHB","level":2,"school":"E","components":{"v":true,"s":true},
         "duration":[{"type":"timed","concentration":true}],"conditionInflict":["paralyzed"],"classes":{"fromClassList":[{"name":"Wizard"},{"name":"Bard"}]}},
        {"name":"Cure Wounds","source":"PHB","level":1,"school":"A","components":{"v":true,"s":true},
         "duration":[{"type":"instant"}],"classes":{"fromClassList":[{"name":"Bard"},{"name":"Cleric"}]}}],
      "item":[{"name":"Cloak of Elvenkind","source":"DMG","type":"W","rarity":"uncommon","reqAttune":true},
              {"name":"Rope","source":"PHB","type":"G","rarity":"none"}],
      "feat":[{"name":"Tough","source":"PHB","entries":["HP."]},
              {"name":"Actor","source":"PHB","ability":[{"cha":1}],"entries":["Acting."]},
              {"name":"War Caster","source":"PHB","prerequisite":[{"spellcasting":true}],"entries":["Casting."]}]})");
    using F = std::map<std::string, dnd::RefFacet>;
    const auto count = [&](dnd::RefKind k, const std::string& q, const F& f) {
        return dnd::searchReferenceFacets(data, k, q, 0, f).size();
    };
    const auto S = dnd::RefKind::Spell;
    // Facets from the data.
    const auto* fireball = data.find(S, "Fireball");
    CHECK(fireball && dnd::refFacetValues(*fireball, "components").size() == 3 &&
          dnd::refFacetValues(*fireball, "damage") == std::vector<std::string>{"Fire"});
    // OR (any) and AND (all) on a list facet, and exclusion.
    dnd::RefFacet bardOrWizard{{"Bard", "Wizard"}, {}, false};
    CHECK(count(S, "", {{"class", bardOrWizard}}) == 3);
    bardOrWizard.matchAll = true;
    CHECK(count(S, "", {{"class", bardOrWizard}}) == 1);            // Hold Person
    CHECK(count(S, "", {{"class", {{}, {"Wizard"}, false}}}) == 1); // Cure Wounds
    CHECK(count(S, "", {{"concentration", {{"Yes"}, {}, false}}}) == 1);
    CHECK(count(S, "", {{"conditions", {{"Paralyzed"}, {}, false}}}) == 1);
    CHECK(count(S, "", {{"source", {{"XPHB"}, {}, false}}}) == 0);
    // Tag search: key:value tags, and a plain word that names a facet value.
    CHECK(count(S, "damage:fire", {}) == 1);
    CHECK(count(S, "class:bard level:1", {}) == 1);
    CHECK(count(S, "evocation", {}) == 1);
    CHECK(count(S, "cure", {}) == 1);
    const auto q = dnd::parseRefQuery(R"(school:"abjuration" heal me)", S);
    CHECK(q.text == "heal me" && q.tags.size() == 1 && q.tags[0].first == "school" && q.tags[0].second == "abjuration");
    CHECK(dnd::parseRefQuery("nope:x", S).tags.empty());
    // Items: attunement; feats: ability bonus, prerequisite, none.
    CHECK(count(dnd::RefKind::Item, "attunement:\"requires attunement\"", {}) == 1);
    CHECK(count(dnd::RefKind::Feat, "", {{"abilityBonus", {{"Charisma"}, {}, false}}}) == 1);
    CHECK(count(dnd::RefKind::Feat, "", {{"prereq", {{"None"}, {}, false}}}) == 2);
    CHECK(count(dnd::RefKind::Feat, "", {{"prereq", {{"Spellcasting"}, {}, false}}}) == 1);
}

TEST(background_suggested_characteristics) {
    dnd::RefEntry bg;
    bg.kind = dnd::RefKind::Background;
    dnd::EntryNode section;
    section.kind = dnd::EntryNode::Kind::Section;
    dnd::EntryNode table;
    table.kind = dnd::EntryNode::Kind::Table;
    table.columns = {"d6", "Personality Trait"};
    table.rows = {{"1", "I idolize a {@b hero}."}, {"2", "I am calm."}};
    dnd::EntryNode flaws = table;
    flaws.columns = {"d6", "Flaw"};
    flaws.rows = {{"1", "I am greedy."}};
    section.children = {table, flaws};
    bg.body = {section};
    const auto j = nlohmann::json::parse(dnd::suggestedCharacteristicsJson(bg));
    CHECK(j["traits"].size() == 2 && j["traits"][0] == "I idolize a hero." && j["flaws"][0] == "I am greedy." &&
          j["ideals"].empty());
}

TEST(reference_item_given_to_character) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({"item":[
      {"name":"Ring of Protection","source":"DMG","type":"RG","rarity":"rare","reqAttune":true,"weight":0.5,
       "bonusAc":"+1","bonusSavingThrow":"+1","entries":["You gain a {@b +1} bonus to AC."]},
      {"name":"Robe of the Archmagi","source":"DMG","type":"W","rarity":"very rare","reqAttune":"by a wizard",
       "entries":["Robe."]},
      {"name":"Longsword","source":"PHB","type":"M","rarity":"none","weight":3,"value":1500,"dmg1":"1d8",
       "property":["V"],"entries":["A sword."]}]})");
    const auto* ring = data.find(dnd::RefKind::Item, "Ring of Protection");
    CHECK(ring != nullptr);
    if (!ring) return;
    const dnd::CharacterItem r = dnd::characterItemFromReference(*ring, 2);
    CHECK(r.name == "Ring of Protection" && r.quantity == 2 && !r.equipped);
    CHECK(r.weight == 0.5 && r.rarity == "Rare" && r.type == "Ring" && r.needsAttunement);
    CHECK(r.effect && r.effect->ac == 1);
    CHECK(r.description.find("+1 bonus to AC") != std::string::npos && r.description.find("{@") == std::string::npos);
    const dnd::CharacterItem robe =
        dnd::characterItemFromReference(*data.find(dnd::RefKind::Item, "Robe of the Archmagi"), 0);
    CHECK(robe.quantity == 1 && robe.rarity == "Very Rare" && robe.attunementNote == "by a wizard");
    const dnd::CharacterItem sword = dnd::characterItemFromReference(*data.find(dnd::RefKind::Item, "Longsword"), 1);
    CHECK(sword.weight == 3 && sword.cost == "15 gp" && sword.properties == "Versatile" && !sword.needsAttunement);
    CHECK(!sword.effect && sword.rarity.empty());
}
