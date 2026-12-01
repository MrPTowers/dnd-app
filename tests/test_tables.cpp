#include "test_framework.h"

#include "core/tables.h"

#include <algorithm>

TEST(tables_markdown_parsing) {
    const std::string note = "---\ntags:\n  - table\n---\n# Forest\n\n## Encounters\n\n| d8 | Encounter |\n|---|---|\n"
                             "| 1-4 | 2d4 wolves |\n| 5-7 | [[Forest Weather]] |\n| 8 | A {@dice 1d6} hour storm |\n\n"
                             "## Loot\n\n- 3x A copper coin\n- A gem\n\n"
                             "## Weighted\n\n| Result | Weight |\n|---|---|\n| Common | 9 |\n| Rare | 1 |\n";
    const auto tables = dnd::parseMarkdownTables(note, "Forest", "World/Tables/Forest.md");
    CHECK(tables.size() == 3);
    if (tables.size() != 3) return;
    CHECK(tables[0].name == "Forest > Encounters" && tables[0].die == 8 && tables[0].rows.size() == 3);
    CHECK(tables[0].rows[1].min == 5 && tables[0].rows[1].max == 7 && tables[0].origin == "vault");
    CHECK(tables[1].name == "Forest > Loot" && tables[1].die == 4 && tables[1].rows[0].max == 3);
    CHECK(tables[2].die == 10 && tables[2].rows[1].min == 10 && tables[2].rows[0].text == "Common");
}

TEST(tables_roll_dice_and_nested) {
    dnd::RandomTable wolves;
    wolves.name = "Wolves";
    wolves.die = 1;
    wolves.rows = {{1, 1, "2d4 wolves and [[Weather]]"}};
    dnd::RandomTable weather;
    weather.name = "Weather";
    weather.die = 2;
    weather.rows = {{1, 2, "Rain"}};
    dnd::Rng rng(5);
    const auto r =
        dnd::rollTable(wolves, rng, [&](const std::string& name) { return name == "Weather" ? &weather : nullptr; });
    CHECK(r.roll == 1 && r.text.find(" (2d4) wolves") != std::string::npos);
    // Tagged dice are rolled once (not again inside the shown formula).
    dnd::RandomTable surge;
    surge.name = "Surge";
    surge.die = 1;
    surge.rows = {{1, 1, "Each creature takes {@damage 1d10} necrotic damage."}};
    const auto once = dnd::rollTable(surge, rng);
    CHECK(once.text.find(" (1d10) necrotic") != std::string::npos && once.text.find("((") == std::string::npos);
    CHECK(std::count(once.text.begin(), once.text.end(), '(') == 1);
    CHECK(r.nested.size() == 1 && r.nested[0].text == "Rain");
    const auto lines = dnd::tableResultLines(r);
    CHECK(lines.size() == 2 && lines[1].rfind("    - **Weather**", 0) == 0);
    // No resolver: nested tables are left as text.
    CHECK(dnd::rollTable(wolves, rng).nested.empty());
}

TEST(tables_5etools_and_note) {
    const auto tables = dnd::parse5etoolsTables(R"json({"table": [
        {"name": "Wild Magic Surge", "source": "PHB", "colLabels": ["{@dice d100}", "Effect"],
         "rows": [["01–02", "Roll on this table at the start of each turn."], ["03–100", "Nothing."]]},
        {"caption": "Trinkets", "source": "XPHB", "colLabels": ["1d4", "Trinket"],
         "rows": [[{"type": "cell", "roll": {"min": 1, "max": 4}}, "A tiny box"]]},
        {"name": "No rows", "rows": []}]})json");
    CHECK(tables.size() == 2);
    if (tables.size() != 2) return;
    // Sorted by name: Trinkets, Wild Magic Surge.
    CHECK(tables[1].die == 100 && tables[1].rows[1].min == 3 && tables[1].rows[1].max == 100 &&
          tables[1].source == "PHB");
    CHECK(tables[0].name == "Trinkets" && tables[0].die == 4 && tables[0].origin == "5etools");
    const std::string note = dnd::tableNoteText("Tavern Drinks", {{2, "Ale"}, {1, "Wine | red"}});
    CHECK(note.find("  - table") != std::string::npos && note.find("| d3 | Result |") != std::string::npos);
    CHECK(note.find("| 1-2 | Ale |") != std::string::npos && note.find("| 3 | Wine \\| red |") != std::string::npos);
    const auto back = dnd::parseMarkdownTables(note, "Tavern Drinks", "x.md");
    CHECK(back.size() == 1 && back[0].die == 3 && back[0].rows[1].text == "Wine | red");
}

TEST(tables_5etools_embedded) {
    const auto tables = dnd::parse5etoolsEmbeddedTables(R"json({"item": [
        {"name": "Trinket", "source": "XPHB", "entries": ["Roll once.", {"type": "table", "caption": "Player's Handbook Trinket Table", "colLabels": ["1d100", "Trinket"],
         "rows": [["01", "A mummified goblin hand"], ["02-100", "A crystal"]]}]},
        {"name": "Bag of Tricks", "source": "DMG", "entries": [{"type": "entries", "entries": [
            {"type": "table", "caption": "Gray Bag", "colLabels": ["d8", "Creature"], "rows": [["1", "Weasel"], ["2-8", "Rat"]]},
            {"type": "table", "colLabels": ["Name", "Cost"], "rows": [["A", "1"]]}]}]},
        {"name": "Plain", "source": "PHB"}]})json",
                                                        "item");
    CHECK(tables.size() == 2);
    if (tables.size() != 2) return;
    CHECK(tables[0].name == "Gray Bag" && tables[0].die == 8 && tables[0].source == "DMG");
    CHECK(tables[1].name == "Trinkets" && tables[1].die == 100 && tables[1].source == "XPHB");
}
