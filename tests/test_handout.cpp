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
