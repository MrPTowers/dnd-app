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
