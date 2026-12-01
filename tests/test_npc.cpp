#include "test_framework.h"

#include "core/npc.h"

#include <sstream>

namespace {
dnd::NpcTables sampleTables() {
    std::istringstream in("# comment\n[occupation]\nBlacksmith | Commoner\nTown guard | Guard\n\n[trait]\nGrumpy\n"
                          "[quirk]\nCollects teeth\n");
    return dnd::parseNpcTables(in);
}

std::vector<dnd::NameTable> sampleNames() {
    dnd::NameTable t;
    t.ancestry = "Dwarf";
    t.masculine = {"Brom"};
    t.feminine = {"Hilda"};
    t.surnames = {"Ironfist"};
    return {t};
}
} // namespace

TEST(npc_tables_parse_and_merge) {
    auto tables = sampleTables();
    CHECK(tables.lists["occupation"].size() == 2 && tables.lists["trait"][0] == "Grumpy");
    const auto note = dnd::parseNpcNote("# NPC Tables\n\n## Occupation\n- Lighthouse keeper | Commoner\n"
                                        "- Blacksmith | Commoner\n\n## Personality\n* Cheerful\n\n## Other\n- x\n");
    CHECK(note.lists.at("occupation").size() == 2 && note.lists.at("trait")[0] == "Cheerful");
    tables.merge(note);
    CHECK(tables.lists["occupation"].size() == 3); // the duplicate blacksmith isn't added twice
    CHECK(tables.lists["trait"].size() == 2);
    const auto starter = dnd::parseNpcNote(dnd::npcNoteTemplate());
    CHECK(starter.lists.empty());
    CHECK(dnd::npcNoteTemplate().find("## Occupation") != std::string::npos);
}

TEST(npc_generate_and_lock) {
    const auto tables = sampleTables();
    const auto names = sampleNames();
    dnd::Rng rng(7);
    dnd::NpcOptions options;
    options.gender = dnd::NameGender::Feminine;
    const auto npc = dnd::generateNpc(tables, names, options, rng);
    CHECK(npc.get(dnd::NpcField::Ancestry) == "Dwarf" && npc.get(dnd::NpcField::Gender) == "Female");
    CHECK(npc.get(dnd::NpcField::Name) == "Hilda Ironfist");
    CHECK(npc.statblock == "Commoner" || npc.statblock == "Guard");
    CHECK(npc.get(dnd::NpcField::Quirk) == "Collects teeth");
    CHECK(npc.get(dnd::NpcField::Voice).empty()); // no table: left empty

    std::array<bool, dnd::kNpcFieldCount> locked{};
    locked[static_cast<std::size_t>(dnd::NpcField::Occupation)] = true;
    auto edited = npc;
    edited.get(dnd::NpcField::Occupation) = "Royal taster";
    edited.statblock = "Noble";
    options.gender = dnd::NameGender::Masculine;
    const auto next = dnd::generateNpc(tables, names, options, rng, &edited, locked);
    CHECK(next.get(dnd::NpcField::Occupation) == "Royal taster" && next.statblock == "Noble");
    CHECK(next.get(dnd::NpcField::Name) == "Brom Ironfist");

    const auto lines = dnd::npcSummaryLines(next);
    CHECK(!lines.empty() && lines[0] == "- **Ancestry:** Dwarf");
}
