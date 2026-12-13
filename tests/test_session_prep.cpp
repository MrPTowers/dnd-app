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

TEST(session_scenes_parse_and_write) {
    const std::string note =
        "---\ntags:\n  - prep\n---\n# Session 3\nOld stuff.\n\n# Session 4\nTonight: the bridge.\n\n"
        "## Scene: The bridge\nStatus: done\nEncounter: [[Bridge trolls]]\nMusic: Tense\nAmbience: Stormy harbor\n"
        "The trolls want a toll. [[Alfonse]] watches.\n\n## Scene: Arcas\n- **Loot:** Hoard CR 5-10\n"
        "Market day.\n\n## Hooks\n- [ ] Ask about the cult\n";
    const auto scenes = dnd::parseScenes(note);
    CHECK(scenes.size() == 2);
    CHECK(scenes[0].title == "The bridge" && scenes[0].done && scenes[0].encounter == "Bridge trolls");
    CHECK(scenes[0].ambience == "Stormy harbor" && scenes[1].ambience.empty()); // #476
    CHECK(scenes[0].music == "Tense" && scenes[0].notes == "The trolls want a toll. [[Alfonse]] watches.");
    CHECK(scenes[1].title == "Arcas" && !scenes[1].done && scenes[1].loot == "Hoard CR 5-10");
    CHECK(scenes[1].notes == "Market day.");

    // Rewriting with the same scenes keeps everything else.
    auto edited = scenes;
    std::swap(edited[0], edited[1]);
    edited[0].done = true;
    const std::string out = dnd::withScenes(note, edited);
    CHECK(out.rfind("---\ntags:\n  - prep\n---\n# Session 3\nOld stuff.", 0) == 0);
    CHECK(out.find("Tonight: the bridge.") != std::string::npos);
    CHECK(out.find("## Hooks\n- [ ] Ask about the cult") != std::string::npos);
    CHECK(out.find("## Scene: Arcas") < out.find("## Scene: The bridge"));
    CHECK(out.find("## Scene: The bridge") < out.find("## Hooks"));
    CHECK(dnd::parseScenes(out) == edited);
    CHECK(dnd::withScenes(out, edited) == out); // stable

    // Removing every scene leaves the rest.
    const std::string none = dnd::withScenes(note, {});
    CHECK(dnd::parseScenes(none).empty() && none.find("## Hooks") != std::string::npos);
    CHECK(none.find("Old stuff.") != std::string::npos);

    // A note without sections gets one; a section without scenes gets them at its end.
    dnd::Scene s;
    s.title = "Ambush";
    const std::string fresh = dnd::withScenes("Some notes.\n", {s});
    CHECK(fresh.find("# Session 1") != std::string::npos && dnd::parseScenes(fresh).size() == 1);
    const std::string added = dnd::withScenes("# Session 5\nPlan.\n", {s});
    CHECK(added == "# Session 5\nPlan.\n\n## Scene: Ambush\n");
}
