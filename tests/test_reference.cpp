#include "test_framework.h"

#include "core/reference.h"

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
