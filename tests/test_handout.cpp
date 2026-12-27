#include "core/character.h"
#include "core/handout.h"
#include "test_framework.h"

TEST(handout_player_safe) {
    const std::string note =
        "---\ntags:\n  - npc\n---\n# Medire Thorne\n\nA scholar of [[Arcas|the trade city]] "
        "%%secretly a cultist%% who studies [[Old Gods#Names]].\n\n%%\nDM notes:\n- weak to fire\n%%\n\n\n"
        "![[portrait.png]]\nShe owes [[Godfrey]] 50 gp.\n";
    CHECK(dnd::hasDmComments(note));
    const std::string safe = dnd::playerSafeText(note, "Medire Thorne");
    CHECK(safe == "A scholar of the trade city who studies Old Gods.\n\nShe owes Godfrey 50 gp.");
    CHECK(safe.find("cultist") == std::string::npos);
    CHECK(safe.find("fire") == std::string::npos);
    CHECK(dnd::playerSafeText("Visible %% hidden forever").find("hidden") == std::string::npos);
    CHECK(!dnd::hasDmComments("plain"));
    CHECK(dnd::playerSafeText("A city %%x%% , often.\n  - indented  item") == "A city, often.\n  - indented item");
    CHECK(dnd::playerSafeText("# Other\ntext", "Title") == "# Other\ntext");
}

TEST(handout_picture_title) {
    CHECK(dnd::pictureTitle("Maps/Testburg (players).png") == "Testburg");
    CHECK(dnd::pictureTitle("Maps/Testburg.png") == "Testburg" && dnd::pictureTitle(" (players).png") == " (players)");
    CHECK(dnd::pictureTitle("Maps/Testburg (winter night, players).png") == "Testburg (winter night)");
}

TEST(handout_library) {
    dnd::Handout all;
    all.id = "aaaa";
    all.title = "Map of Arcas";
    all.image = "/tmp/arcas.png";
    all.revealed = "2026-12-01 20:00";
    dnd::Handout secret;
    secret.id = "bbbb";
    secret.title = "Letter";
    secret.text = "Meet me *at dawn*.";
    secret.note = "Sagar/Letter.md";
    secret.players = {"Icarus"};
    secret.revealed = "2026-12-02 21:00";
    secret.shown = 42;
    const std::vector<dnd::Handout> list{all, secret};

    CHECK(dnd::handoutVisibleTo(all, "Elm"));
    CHECK(dnd::handoutVisibleTo(secret, "icarus"));
    CHECK(!dnd::handoutVisibleTo(secret, "Elm"));
    CHECK(!dnd::handoutVisibleTo(secret, ""));
    CHECK(dnd::handoutAudience(all) == "Everyone");
    CHECK(dnd::handoutAudience(secret) == "Icarus");

    const auto back = dnd::handoutsFromJson(dnd::handoutsToJson(list));
    CHECK(back.size() == 2);
    CHECK(back[1].players.size() == 1 && back[1].players[0] == "Icarus");
    CHECK(back[1].note == "Sagar/Letter.md" && back[1].shown == 42 && back[1].text == secret.text);
    CHECK(dnd::handoutsFromJson("not json").empty());

    auto copy = list;
    CHECK(dnd::findNoteHandout(copy, "Sagar/Letter.md") == &copy[1]);
    CHECK(dnd::findNoteHandout(copy, "") == nullptr);

    const std::string forIcarus = dnd::handoutsPageJson(list, "Icarus");
    CHECK(forIcarus.find("Letter") < forIcarus.find("Map of Arcas")); // newest first
    CHECK(forIcarus.find("/tmp/arcas.png") == std::string::npos);     // no file paths
    CHECK(dnd::handoutsPageJson(list, "Elm").find("Letter") == std::string::npos);
    CHECK(dnd::handoutsPageJson(list, "").find("Letter") == std::string::npos); // public: everyone's only

    CHECK(dnd::withJsonField("{\"a\":1}", "h", "[]") == "{\"a\":1,\"h\":[]}");
    CHECK(dnd::withJsonField("{}", "h", "[]") == "{\"h\":[]}");
}

TEST(handout_dm_notes_section) {
    const std::string note = "---\ntags: [pc]\n---\n# Icarus\n\nA wizard.\n\n## DM notes\nHis sister is the villain.\n"
                             "\n### Plot\nSecret heir.\n\n## Sheet (DnD Toolbox)\nLevel 3\n";
    CHECK(dnd::noteSection(note, "dm notes") == "His sister is the villain.\n\n### Plot\nSecret heir.");
    CHECK(dnd::noteSection(note, "Missing").empty());
    // Players never see it, even when the PC note itself is revealed.
    const std::string safe = dnd::playerSafeText(note, "Icarus");
    CHECK(safe.find("villain") == std::string::npos && safe.find("Secret heir") == std::string::npos);
    CHECK(safe.find("A wizard.") != std::string::npos && safe.find("Level 3") != std::string::npos);

    // Replaced in place, the rest kept; added at the end when missing; removed when empty.
    const std::string edited = dnd::withNoteSection(note, dnd::kDmNotesHeading, "New plan.");
    CHECK(dnd::noteSection(edited, "DM notes") == "New plan.");
    CHECK(edited.find("## Sheet (DnD Toolbox)\nLevel 3") != std::string::npos);
    CHECK(edited.find("Secret heir") == std::string::npos && edited.find("A wizard.") != std::string::npos);
    CHECK(edited.find("New plan.\n\n## Sheet") != std::string::npos);
    const std::string added = dnd::withNoteSection("# Vex\n\nRogue.\n", "DM notes", "Owes the guild.");
    CHECK(added == "# Vex\n\nRogue.\n\n## DM notes\nOwes the guild.\n");
    CHECK(dnd::withNoteSection(added, "DM notes", "  ") == "# Vex\n\nRogue.\n");
    // A "## DM notes" line inside a code block isn't the section.
    CHECK(dnd::noteSection("```\n## DM notes\nx\n```\n", "DM notes").empty());
}

TEST(handout_dm_notes_survive_pc_summary) {
    dnd::Character c;
    c.name = "Icarus";
    c.classes = {{"Wizard", "", 3, 6, 0}};
    const std::string note = dnd::withNoteSection("# Icarus\n\nA wizard.\n", dnd::kDmNotesHeading, "Secret heir.");
    const std::string synced = dnd::pcNoteWithSummary(note, c);
    CHECK(dnd::noteSection(synced, "DM notes") == "Secret heir.");
    CHECK(dnd::noteSection(dnd::pcNoteWithSummary(synced, c), "DM notes") == "Secret heir.");
}
