#include "test_framework.h"

#include "core/vault.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace fs = std::filesystem;

namespace {
std::string copyVault(const std::string& name) {
    const std::string dir = "test_vaultindex_" + name;
    fs::remove_all(dir);
    fs::copy(std::string(DND_TEST_FIXTURES) + "/vault", dir, fs::copy_options::recursive);
    return dir;
}
} // namespace

TEST(vault_parse_wikilinks) {
    const auto links = dnd::parseWikiLinks("A [[Elm]] and ![[map.png]] then [[Annabar#History|old days]].\n"
                                           "```\n[[ignored]]\n```\n[[Places/Annabar.md]]");
    CHECK(links.size() == 4);
    if (links.size() != 4) return;
    CHECK(links[0].target == "Elm" && !links[0].embed);
    CHECK(links[1].target == "map.png" && links[1].embed);
    CHECK(links[2].target == "Annabar" && links[2].heading == "History" && links[2].alias == "old days");
    CHECK(links[3].target == "Places/Annabar");
}

TEST(vault_index_notes_tags_links) {
    const std::string root = copyVault("index");
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    CHECK(vault.notes().size() == 11);
    const auto* annabar = vault.find("World/Places/Annabar.md");
    CHECK(annabar != nullptr);
    if (!annabar) return;
    CHECK(annabar->title == "Annabar" && annabar->folder == "World/Places");
    CHECK(std::find(annabar->tags.begin(), annabar->tags.end(), "region") != annabar->tags.end());
    CHECK(std::find(annabar->tags.begin(), annabar->tags.end(), "city") != annabar->tags.end()); // inline #tag
    CHECK(annabar->aliases.size() == 1 && annabar->aliases[0] == "The Capital");
    CHECK(annabar->links.size() == 2); // code block link ignored
    CHECK(vault.withTag("pc").size() == 2);
    CHECK(vault.text("World/Places/Annabar.md")->find("Seat of") != std::string::npos);
    // A path typed with a trailing slash indexes the same notes (#463).
    dnd::VaultIndex slashed;
    CHECK(slashed.open(root + "/") && slashed.notes().size() == 11 && slashed.find("World/Places/Annabar.md"));
    fs::remove_all(root);
}

TEST(vault_resolve_like_obsidian) {
    const std::string root = copyVault("resolve");
    dnd::VaultIndex vault;
    vault.open(root);
    const auto* medire = vault.resolve("medire thorne");
    CHECK(medire && medire->path == "World/Characters/NPCs/Medire Thorne.md");
    const auto* byAlias = vault.resolve("The Capital");
    CHECK(byAlias && byAlias->title == "Annabar");
    CHECK(vault.resolve("Places/Annabar") == vault.resolve("Annabar"));
    // Two notes called "Notes": the one closest to the linking note wins.
    const auto* fromCampaign = vault.resolve("Notes", "World/Campaigns/The Test/Session.md");
    CHECK(fromCampaign && fromCampaign->path == "World/Campaigns/The Test/Notes.md");
    const auto* fromCharacters = vault.resolve("Notes", "World/Characters/PCs/Elm.md");
    CHECK(fromCharacters && fromCharacters->path == "World/Characters/Notes.md");
    CHECK(vault.resolve("Nobody") == nullptr);
    CHECK(vault.resolveAttachment("map.png", "World/Places/Annabar.md") == "World/Assets/map.png");
    const auto back = vault.backlinks("World/Places/Annabar.md");
    CHECK(back.size() == 1 && back[0]->path == "World/Campaigns/The Test/Notes.md");
    fs::remove_all(root);
}

TEST(vault_search_and_folders) {
    const std::string root = copyVault("search");
    dnd::VaultIndex vault;
    vault.open(root);
    const auto hits = vault.search("annabar");
    CHECK(!hits.empty() && hits[0].note->title == "Annabar"); // title match first
    CHECK(hits.size() >= 2);                                  // also the note that mentions it
    const auto body = vault.search("palace");
    CHECK(body.size() == 1 && body[0].snippet == "Gala at the palace.");
    CHECK(vault.search("").empty());
    const auto folders = vault.folders();
    CHECK(std::find(folders.begin(), folders.end(), "World") != folders.end());
    CHECK(std::find(folders.begin(), folders.end(), "World/Campaigns/The Test") != folders.end());
    fs::remove_all(root);
}

TEST(vault_refresh_picks_up_changes) {
    const std::string root = copyVault("refresh");
    dnd::VaultIndex vault;
    vault.open(root);
    const int gen = vault.generation();
    CHECK(!vault.refresh()); // nothing changed
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::ofstream(root + "/World/Characters/NPCs/Hugo.md") << "---\ntags: [npc]\n---\nKnows [[Elm]].\n";
    std::ofstream(root + "/World/Places/Annabar.md", std::ios::app) << "\nNow with [[Hugo]].\n";
    fs::remove(root + "/World/Characters/Notes.md");
    CHECK(vault.refresh());
    CHECK(vault.generation() > gen);
    CHECK(vault.find("World/Characters/NPCs/Hugo.md") != nullptr);
    CHECK(vault.find("World/Characters/Notes.md") == nullptr);
    CHECK(vault.backlinks("World/Characters/NPCs/Hugo.md").size() == 1);
    // Lookups and backlinks follow the change (#463), and a copy keeps working on its own.
    const dnd::VaultIndex copy = vault;
    CHECK(vault.resolve("hugo") && vault.resolve("hugo")->path == "World/Characters/NPCs/Hugo.md");
    CHECK(vault.resolve("Characters/NPCs/Hugo") == vault.resolve("Hugo"));
    CHECK(vault.resolve("Elm") && !vault.backlinks(vault.resolve("Elm")->path).empty()); // Hugo knows Elm
    CHECK(vault.setText("World/Characters/NPCs/Hugo.md", "Changed text"));
    CHECK(vault.text("World/Characters/NPCs/Hugo.md") == std::string("Changed text"));
    CHECK(copy.text("World/Characters/NPCs/Hugo.md")->find("Knows") != std::string::npos); // shared text untouched
    CHECK(!vault.search("changed").empty());
    CHECK(vault.withTag("npc").size() == 2);
    fs::remove_all(root);
}

TEST(vault_template_and_folder_match) {
    namespace fs = std::filesystem;
    const std::string root = "test_vault_templates";
    fs::remove_all(root);
    auto write = [&](const std::string& rel, const std::string& text) {
        fs::create_directories(fs::path(root + "/" + rel).parent_path());
        std::ofstream(root + "/" + rel) << text;
    };
    write("Templates/Template, Settlement.md", "---\ntags:\n  - settlement\n---\n# x\n");
    write("Templates/Template, NPC.md", "---\ntags:\n  - npc\n---\n# x\n");
    write("World/Cities/Annabar.md", "---\ntags:\n  - settlement\n---\n");
    write("World/Cities/Eastbridge.md", "---\ntags:\n  - settlement\n---\n");
    write("World/Cities/Readme.md", "# about\n");
    write("World/People/Medire.md", "---\ntags:\n  - npc\n---\n");
    write("World/Mixed/A.md", "---\ntags:\n  - npc\n---\n");
    write("World/Mixed/B.md", "# b\n");
    write("World/Mixed/C.md", "# c\n");
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    CHECK(dnd::templateForFolder(vault, "World/Cities") == "Templates/Template, Settlement.md");
    CHECK(dnd::templateForFolder(vault, "World/People") == "Templates/Template, NPC.md");
    CHECK(dnd::templateForFolder(vault, "World/Mixed").empty()); // under half
    CHECK(dnd::templateForFolder(vault, "Templates").empty());
    CHECK(dnd::folderForTemplate(vault, "Templates/Template, Settlement.md") == "World/Cities");
    CHECK(dnd::folderForTemplate(vault, "Templates/Template, NPC.md") == "World/Mixed"); // ties: first folder
    fs::remove_all(root);
}
