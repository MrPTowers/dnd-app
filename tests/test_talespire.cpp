#include "core/handout.h"
#include "core/talespire.h"
#include "test_framework.h"

TEST(talespire_dice_links) {
    auto r = dnd::taleSpireRoll("Goblin 2: Scimitar", "1d20 + 4");
    CHECK(r.has_value());
    CHECK(r->url == "talespire://dice/Goblin%202%20Scimitar:1d20+4");
    CHECK(r->note.empty());
    CHECK(dnd::taleSpireRoll("", "2d6+1d4-1")->url == "talespire://dice/2d6+1d4-1");
    CHECK(dnd::taleSpireRoll("", "d20+d4")->dice == "1d20+1d4");
    r = dnd::taleSpireRoll("Save", "2d20kh1+3");
    CHECK(r.has_value());
    CHECK(r->dice == "2d20+3");
    CHECK(r->note.find("advantage") == 0);
    CHECK(dnd::taleSpireRoll("", "2d20kl1")->note.find("disadvantage") == 0);
    CHECK(!dnd::taleSpireRoll("", "4d6kh3").has_value());
    CHECK(!dnd::taleSpireRoll("", "1d6!").has_value());
    CHECK(!dnd::taleSpireRoll("", "(1d8+2)*2").has_value());
    CHECK(!dnd::taleSpireRoll("", "4dF").has_value());
    CHECK(!dnd::taleSpireRoll("", "").has_value());
}

TEST(talespire_slab_notes) {
    dnd::Slab slab;
    slab.name = "The Rusty Anchor";
    slab.tags = {"tavern", "interior"};
    slab.image = "Assets/Tavern.png";
    slab.description = "A two-floor harbour tavern.";
    slab.code = "H4sIAAAAAAAACzv\n";
    const std::string text = dnd::slabNoteText(slab);
    CHECK(text.find("dnd-toolbox/slab") != std::string::npos);
    CHECK(text.find("```talespire-slab\nH4sIAAAAAAAACzv\n```") != std::string::npos);
    const auto back = dnd::parseSlabNote(text, "Rusty Anchor");
    CHECK(back.has_value());
    CHECK(back->name == "The Rusty Anchor");
    CHECK((back->tags == std::vector<std::string>{"tavern", "interior"}));
    CHECK(back->image == "Assets/Tavern.png");
    CHECK(back->description == "A two-floor harbour tavern.");
    CHECK(back->code == "H4sIAAAAAAAACzv");
    CHECK(dnd::slabMatches(*back, "harbour TAVERN"));
    CHECK(!dnd::slabMatches(*back, "forest"));
    CHECK(!dnd::parseSlabNote("# Just a note\n", "Note").has_value());
}

TEST(talespire_slab_note_parts) {
    dnd::Slab slab;
    slab.name = "Old Crypt slab";
    slab.description = "Built from the battle map Old Crypt.";
    slab.code = "AAA";
    slab.parts = {{"20 x 20 squares, place it first", "AAA"}, {"its top left corner 20 right of part 1's", "BBB"}};
    slab.skipped = {"Bathtub x2"};
    slab.secrets = {"Between room 3 and room 4 (12 across, 7 down)"};
    const std::string text = dnd::slabNoteText(slab);
    const auto back = dnd::parseSlabNote(text, "x");
    CHECK(back && back->code == "AAA" && back->description == slab.description);
    CHECK(back->parts.size() == 2 && back->parts[1].code == "BBB" && back->parts[1].where == slab.parts[1].where);
    CHECK(back->skipped == slab.skipped && back->secrets == slab.secrets);
    CHECK(dnd::slabNoteText(*back) == text);
    // Players who are shown the note never get the secret doors.
    const std::string shared = dnd::playerSafeText(text);
    CHECK(shared.find("Bathtub") != std::string::npos);
    CHECK(shared.find("ecret") == std::string::npos && shared.find("room 3") == std::string::npos);
    // Another code block in a part's section isn't a part.
    const auto extra = dnd::parseSlabNote(text + "\n```\nmy own block\n```\n- mine\n", "x");
    CHECK(extra && extra->parts.size() == 2);
}

TEST(talespire_minis_table) {
    std::string note = dnd::minisNoteText();
    CHECK(dnd::parseMinisTable(note).empty());
    note = dnd::setMiniRow(note, "Hobgoblin Captain", "Hobgoblin (red)");
    note = dnd::setMiniRow(note, "Goblin", "Goblin");
    note = dnd::setMiniRow(note, "goblin", "Goblin Archer");
    const auto minis = dnd::parseMinisTable(note);
    CHECK(minis.size() == 2);
    CHECK(minis.at("hobgoblin captain") == "Hobgoblin (red)");
    CHECK(minis.at("goblin") == "Goblin Archer");
    CHECK(note.find("TaleSpire Minis") != std::string::npos);
    // A note with text after the table keeps it.
    const std::string custom = "Intro\n\n| Monster | Mini |\n|---|---|\n| Wolf | Dire wolf |\n\nNotes below.\n";
    const std::string updated = dnd::setMiniRow(custom, "Bandit", "Human bandit");
    CHECK(updated.find("| Wolf | Dire wolf |\n| Bandit | Human bandit |\n\nNotes below.") != std::string::npos);
    CHECK(dnd::miniLookupName("Goblin 2", "") == "Goblin");
    CHECK(dnd::miniLookupName("Boss", "Bugbear Chief|MM") == "Bugbear Chief");
    CHECK(dnd::miniLookupName("Room 101 Guard", "") == "Room 101 Guard");
}
