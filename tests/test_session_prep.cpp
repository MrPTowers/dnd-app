#include "core/note.h"
#include "core/session_prep.h"
#include "test_framework.h"

TEST(session_prep_last_section) {
    const std::string note = "---\ntags:\n  - utility\n---\n# Session 1\n\nShip attacked by [[Captain Rogers]]\n"
                             "# Session 2\n\n- [ ] Ask about the [[Bridge|bridge]]\n- [x] Done thing\n"
                             "Meet [[Alfonse Vesper]] at [[Arcas]], then [[Alfonse Vesper]] again. ![[map.png]]\n"
                             "## Scenery\n- Rice fields\n";
    const auto section = dnd::lastPrepSection(note);
    CHECK(section.heading == "Session 2");
    CHECK(section.body.find("Scenery") != std::string::npos); // sub-headings stay in the section
    CHECK(section.body.find("Captain Rogers") == std::string::npos);
    CHECK((dnd::prepLinks(section.body) == std::vector<std::string>{"Bridge", "Alfonse Vesper", "Arcas"}));
    CHECK((dnd::openTodos(section.body) == std::vector<std::string>{"Ask about the [[Bridge|bridge]]"}));
    CHECK(dnd::lastPrepSection("no headings [[A]]").body == "no headings [[A]]");
    CHECK(dnd::lastPrepSection("## One\na\n## Two\nb\n").heading == "Two");
}

TEST(session_prep_pins) {
    const auto pins = dnd::parsePins("note:Sagar/NPCs/Medire.md; ref:3|MM|Goblin;bad;note:Sagar/NPCs/Medire.md");
    CHECK(pins.size() == 2);
    CHECK(pins[1].kind == "ref");
    CHECK(pins[1].value == "3|MM|Goblin");
    CHECK(dnd::parsePins(dnd::serializePins(pins)) == pins);
    CHECK(dnd::noteCategory("Sagar/Characters/NPCs", {}) == "NPC");
    CHECK(dnd::noteCategory("Sagar/Places/Arcas", {}) == "Place");
    CHECK(dnd::noteCategory("Misc", {"dnd/npc"}) == "NPC");
    CHECK(dnd::noteCategory("Misc", {}).empty());
}

TEST(session_prep_pins_in_properties) {
    const std::vector<dnd::SessionPin> pins = {{"note", "Sagar/NPCs/Medire Thorne.md"}, {"ref", "3|MM|Goblin: Boss"}};
    dnd::Note note = dnd::Note::parse("---\ndnd-toolbox: campaign\n---\n# Test\n");
    note.set("session-pins", dnd::serializePins(pins));
    const dnd::Note back = dnd::Note::parse(note.serialize());
    CHECK(dnd::parsePins(back.get("session-pins", "")) == pins);
}
