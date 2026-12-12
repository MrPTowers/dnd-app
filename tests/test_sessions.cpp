#include "test_framework.h"

#include "core/campaign.h"
#include "core/note.h"
#include "core/sessions.h"
#include "core/storage.h"

#include <filesystem>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace fs = std::filesystem;

namespace {
std::string copyVault(const std::string& name) {
    const std::string dir = "test_sessions_" + name;
    fs::remove_all(dir);
    fs::copy(std::string(DND_TEST_FIXTURES) + "/vault", dir, fs::copy_options::recursive);
    return dir;
}
} // namespace

TEST(sessions_list_guess_folder) {
    const std::string root = copyVault("list");
    dnd::VaultIndex vault;
    vault.open(root);
    const auto tt = dnd::listSessions(vault, "TT");
    CHECK(tt.size() == 2 && tt[0].number == 1 && tt[1].title == "2026-05-03");
    CHECK(tt[0].date == "2026-04-26"); // trailing space in the property is ignored
    CHECK(dnd::listSessions(vault, "").size() == 3);
    CHECK(dnd::guessSessionGroup(vault) == "TT");
    CHECK(dnd::sessionFolder(vault) == "Session notes");
    // A campaign's new session notes stay inside it (#466).
    CHECK(dnd::sessionFolderFor(vault, "Campaigns/New") == "Campaigns/New/Sessions");
    CHECK(dnd::sessionFolderFor(vault, "") == "Session notes");
    fs::create_directories(root + "/Campaigns/Old/Log");
    dnd::writeFileAtomic(root + "/Campaigns/Old/Log/s1.md", "---\nsession: 1\ntags:\n  - dnd/session\n---\n");
    vault.refresh();
    CHECK(dnd::sessionFolderFor(vault, "Campaigns/Old") == "Campaigns/Old/Log");
    CHECK(dnd::sessionFolderFor(vault, "Campaigns/Ol") == "Campaigns/Ol/Sessions"); // not a prefix match
    fs::remove_all(root);
}

TEST(sessions_create_next_and_link_previous) {
    const std::string root = copyVault("create");
    dnd::VaultIndex vault;
    vault.open(root);
    std::string error;
    const auto created = dnd::createSessionNote(vault, "2026-05-10", "TT", &error);
    CHECK(created.has_value());
    if (!created) return;
    CHECK(created->note.number == 3 && created->note.path == "Session notes/2026-05-10.md" && created->updatedPrevious);
    const auto text = *dnd::readFile(root + "/Session notes/2026-05-10.md");
    const auto note = dnd::Note::parse(text);
    CHECK(note.get("group", "") == "TT" && note.getInt("session", 0) == 3);
    CHECK(text.find("> **Previous:** [[2026-05-03]]") != std::string::npos);
    CHECK(text.find("## Live Notes") != std::string::npos);
    CHECK(dnd::readFile(root + "/Session notes/2026-05-03.md")->find("> **Next:** [[2026-05-10]]") !=
          std::string::npos);
    // Same date again fails.
    vault.refresh();
    CHECK(!dnd::createSessionNote(vault, "2026-05-10", "TT", &error).has_value());
    // A group's first session.
    const auto first = dnd::createSessionNote(vault, "2026-06-01", "NEW");
    CHECK(first && first->note.number == 1 && !first->updatedPrevious);
    // A campaign's own Sessions folder (vault layout) can be given explicitly.
    vault.refresh();
    const auto inCampaign = dnd::createSessionNote(vault, "2026-06-08", "NEW", nullptr, "Campaigns/New/Sessions");
    CHECK(inCampaign && inCampaign->note.path == "Campaigns/New/Sessions/2026-06-08.md" &&
          inCampaign->note.number == 2);
    fs::remove_all(root);
}

TEST(sessions_append_to_toolbox_section) {
    const std::string base = "# Session\n\n## Live Notes\n\nThings happened.\n";
    const std::string once = dnd::appendToToolboxSection(base, "Combat: Goblin ambush", {"- Won in 3 rounds"});
    CHECK(once == base + "\n## DnD Toolbox\n\n### Combat: Goblin ambush\n\n- Won in 3 rounds\n");
    const std::string twice = dnd::appendToToolboxSection(once, "Loot", {"- 120 gp"});
    CHECK(twice.find("- Won in 3 rounds\n\n### Loot\n\n- 120 gp\n") != std::string::npos);
    CHECK(twice.find("## DnD Toolbox") == twice.rfind("## DnD Toolbox")); // heading only once
    // Toolbox section followed by the user's own section: insert before it.
    const std::string middle = "## DnD Toolbox\n\n- old\n\n## Afterthoughts\n\nnotes\n";
    const std::string out = dnd::appendToToolboxSection(middle, "", {"- new"});
    CHECK(out == "## DnD Toolbox\n\n- old\n\n- new\n\n## Afterthoughts\n\nnotes\n");
}

TEST(sessions_next_link_and_campaign_group) {
    CHECK(dnd::setNextLink("> **Next:** N/A\nx", "2026-05-10") == "> **Next:** [[2026-05-10]]\nx");
    CHECK(dnd::setNextLink("no navigation", "x") == "no navigation");
    const std::string root = copyVault("group");
    auto campaign = dnd::Campaign::open(root, "World/Campaigns/The Test", true);
    CHECK(campaign && campaign->sessionGroup().empty());
    if (!campaign) return;
    CHECK(campaign->setSessionGroup("TT"));
    CHECK(campaign->sessionGroup() == "TT");
    fs::remove_all(root);
}

TEST(sessions_from_vault_template) {
    const std::string tpl = "---\ndate: <% tp.date.now(\"YYYY-MM-DD\") %>\ngroup:\nsession:\ngame-date-start:\n"
                            "tags:\n  - dnd/session\n---\n\n> [!abstract] Navigation\n> **Previous:** \n"
                            "> **Next:** N/A\n\n## Recap\n\n## Live Notes\n";
    const std::string text = dnd::sessionNoteFromTemplate(tpl, "2026-05-10", "TT", 3, "2026-05-03");
    const auto note = dnd::Note::parse(text);
    CHECK(note.get("date", "") == "2026-05-10" && note.get("group", "") == "TT" && note.getInt("session", 0) == 3);
    CHECK(note.has("game-date-start") && note.getList("tags").size() == 1);
    CHECK(text.find("> **Previous:** [[2026-05-03]]") != std::string::npos);
    CHECK(text.find("## Recap") != std::string::npos && text.find("<%") == std::string::npos);
    // No navigation in the template: one is added; the session tag too.
    const std::string bare = dnd::sessionNoteFromTemplate("# Session\n", "2026-05-10", "TT", 1, "");
    CHECK(bare.find("> **Previous:** N/A") != std::string::npos && bare.find("dnd/session") != std::string::npos);
    // createSessionNote picks up "Template, Session" from the vault's Templates folder.
    const std::string root = copyVault("template");
    fs::create_directories(root + "/Templates");
    CHECK(dnd::writeFileAtomic(root + "/Templates/Template, Session.md", tpl));
    dnd::VaultIndex vault;
    vault.open(root);
    CHECK(dnd::vaultTemplate(vault, "Session").has_value() && !dnd::vaultTemplate(vault, "Nope"));
    const auto created = dnd::createSessionNote(vault, "2026-05-10", "TT");
    CHECK(created && dnd::readFile(root + "/" + created->note.path)->find("## Recap") != std::string::npos);
    CHECK(dnd::listSessions(vault, "TT").size() == 2); // the template itself isn't a session
    fs::remove_all(root);
}
