#include "test_framework.h"

#include "core/reorganize.h"
#include "core/storage.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string npc(const std::string& extra = "") { return "---\ntags:\n  - npc\n" + extra + "---\n# NPC\n"; }

// A small world: NPCs by region, places by region, two campaigns, and messy notes.
std::string makeVault() {
    const fs::path root = "test_reorganize_vault";
    fs::remove_all(root);
    fs::create_directories(root / ".obsidian");
    for (const char* name : {"A", "B", "C"})
        write(root / "W/Characters/NPCs/Tengenmar" / (std::string(name) + ".md"), npc());
    write(root / "W/Characters/NPCs/Vishnar/D.md", npc());
    write(root / "W/Characters/NPCs/Vishnar/E.md", npc());
    write(root / "W/Lore/Places/Vishnar/Port Town.md", "---\ntags:\n  - region\n---\n# Port Town\n");
    write(root / "W/Lore/Places/Tegenmar/Capital.md", "---\ntags:\n  - region\n---\n# Capital\n");
    write(root / "W/Campaigns/Alpha/PCs/Hero.md", "---\ntags:\n  - pc\n---\n");
    write(root / "W/Campaigns/Beta/PCs/Other.md", "---\ntags:\n  - pc\n---\n");
    write(root / "Templates/NPC.md", npc());
    // Messy notes
    write(root / "Unsorted/Sailor.md", npc() + "Lives in [[Port Town]].\n");
    write(root / "Unsorted/Guard.md", npc("location: \"[[Capital]]\"\n")); // Tegenmar ~ Tengenmar
    write(root / "Unsorted/Loner.md", npc());
    write(root / "Unsorted/Session.md", "---\ntags:\n  - dnd/session\ngroup: AL\n---\n");
    write(root / "Unsorted/New PC.md", "---\ntags:\n  - pc\ncampaign: \"[[Beta]]\"\n---\n");
    write(root / "Unsorted/Random.md", "no tags here\n");
    write(root / "W/Characters/NPCs/Dup.md", npc());
    write(root / "Unsorted/Dup.md", npc()); // would land on W/Characters/NPCs/Dup.md
    write(root / "Loose.md", npc());
    // A tag that only lives inside one campaign, and notes for the world/campaign rules.
    write(root / "W/Campaigns/Alpha/Quests/Q1.md", "---\ntags:\n  - quest\n---\n");
    write(root / "W/Campaigns/Alpha/Quests/Q2.md", "---\ntags:\n  - quest\n---\n");
    write(root / "Unsorted/Shared Quest.md", "---\ntags:\n  - quest\n---\n");
    write(root / "W/Campaigns/Alpha/Misc/Villager.md", npc());
    write(root / "W/Campaigns/Alpha/Misc/Plans.md", "campaign-only notes, no tags\n");
    return root.string();
}
} // namespace

TEST(reorganize_homes_and_regions) {
    dnd::VaultIndex vault;
    CHECK(vault.open(makeVault()));
    CHECK(dnd::detectWorldFolder(vault) == "W");
    const std::vector<std::string> messy = {"", "Unsorted"};
    CHECK(dnd::homeFolderFor(vault, "npc", "W", messy) == "W/Characters/NPCs");
    CHECK(dnd::homeFolderFor(vault, "npc", "W").empty()); // counting the messy notes, no folder has 75%
    CHECK(dnd::homeFolderFor(vault, "shop", "W") == "W/World Lore/Shops"); // default for app-made kinds
    CHECK(dnd::homeFolderFor(vault, "pc", "W", messy) == "W/Campaigns");
    CHECK(dnd::isProtectedFolder("Templates") && dnd::isProtectedFolder("W/DnD Toolbox/Party"));
    CHECK(!dnd::isProtectedFolder("Unsorted"));
    CHECK(dnd::editDistance("Tegenmar", "Tengenmar") == 1);
    const auto* sailor = vault.find("Unsorted/Sailor.md");
    CHECK(sailor && dnd::regionFor(vault, *sailor, "W/Characters/NPCs") == "Vishnar");
    const auto* guard = vault.find("Unsorted/Guard.md");
    CHECK(guard && dnd::regionFor(vault, *guard, "W/Characters/NPCs") == "Tengenmar");
}

TEST(reorganize_plan) {
    dnd::VaultIndex vault;
    CHECK(vault.open(makeVault()));
    dnd::ReorgOptions options;
    options.includedFolders = {"Unsorted"};
    options.sessionGroups = {{"AL", "W/Campaigns/Alpha"}, {"BE", "W/Campaigns/Beta"}};
    const auto moves = dnd::planReorganization(vault, options);
    auto find = [&](const std::string& from) -> const dnd::PlannedMove* {
        for (const auto& m : moves)
            if (m.from == from) return &m;
        return nullptr;
    };
    CHECK(find("Loose.md") == nullptr); // not in an included folder
    const auto* sailor = find("Unsorted/Sailor.md");
    CHECK(sailor && sailor->to == "W/Characters/NPCs/Vishnar/Sailor.md" && !sailor->unsure);
    const auto* guard = find("Unsorted/Guard.md");
    CHECK(guard && guard->to == "W/Characters/NPCs/Tengenmar/Guard.md");
    const auto* loner = find("Unsorted/Loner.md");
    CHECK(loner && loner->to == "W/Characters/NPCs/Loner.md");
    const auto* session = find("Unsorted/Session.md");
    CHECK(session && session->to == "W/Campaigns/Alpha/Sessions/Session.md");
    const auto* pc = find("Unsorted/New PC.md");
    CHECK(pc && pc->to == "W/Campaigns/Beta/PCs/New PC.md");
    const auto* random = find("Unsorted/Random.md");
    CHECK(random && random->unsure && random->to.empty());
    const auto* clash = find("Unsorted/Dup.md");
    CHECK(clash && clash->unsure && clash->reason.find("already exists") != std::string::npos);
    CHECK(!moves.empty() && !moves.front().unsure && moves.back().unsure); // sure moves first
    CHECK(sailor->scope == "world" && session->scope == "Alpha" && pc->scope == "Beta");
    // A shared note never moves into a campaign, even when its tag only lives there.
    const auto* quest = find("Unsorted/Shared Quest.md");
    CHECK(quest && quest->unsure && quest->reason.find("shared note") != std::string::npos);

    // Root notes are DM tools: never moved.
    options.includedFolders = {""};
    CHECK(dnd::planReorganization(vault, options).empty());

    // Campaign notes tagged #npc may move out to the shared world folders.
    options.includedFolders = {"Unsorted", "W/Campaigns/Alpha/Misc"};
    const dnd::PlannedMove* villager = nullptr;
    const auto campaignMoves = dnd::planReorganization(vault, options);
    for (const auto& m : campaignMoves)
        if (m.from == "W/Campaigns/Alpha/Misc/Villager.md") villager = &m;
    CHECK(villager && villager->to == "W/Characters/NPCs/Villager.md" && villager->scope == "world");
    for (const auto& m : campaignMoves) CHECK(m.from != "W/Campaigns/Alpha/Misc/Plans.md"); // stays in its campaign
    CHECK(dnd::campaignFolderOf("W/Campaigns/Alpha/PCs/Hero.md", {"W/Campaigns/Alpha"}) == "W/Campaigns/Alpha");
}

TEST(reorganize_rewrite_links) {
    const std::map<std::string, std::string> moved = {{"Unsorted/Sailor.md", "W/NPCs/Sailor.md"},
                                                      {"Unsorted/map.png", "W/NPCs/map.png"}};
    int changes = 0;
    // Another note pointing at the moved one.
    std::string text = "See [[Unsorted/Sailor|the sailor]], [[Sailor]] and [[Unsorted/Sailor#Past]].\n"
                       "Also [link](Unsorted/Sailor.md) and [abs](/Unsorted/Sailor.md#x) and [web](https://a.b/c.md).\n"
                       "```\n[[Unsorted/Sailor]]\n```\n";
    std::string out = dnd::rewriteLinks(text, "Index.md", "Index.md", moved, &changes);
    CHECK(out.find("[[W/NPCs/Sailor|the sailor]]") != std::string::npos);
    CHECK(out.find("[[Sailor]]") != std::string::npos); // plain links still work by name
    CHECK(out.find("[[W/NPCs/Sailor#Past]]") != std::string::npos);
    CHECK(out.find("[link](W/NPCs/Sailor.md)") != std::string::npos);
    CHECK(out.find("[abs](/W/NPCs/Sailor.md#x)") != std::string::npos);
    CHECK(out.find("https://a.b/c.md") != std::string::npos);
    CHECK(out.find("```\n[[Unsorted/Sailor]]\n```") != std::string::npos); // code untouched
    CHECK(changes == 4);
    // The moved note's own relative links are recomputed.
    text = "Home: [port](../W/Places/Port%20Town.md) ![[Unsorted/map.png]]\n";
    out = dnd::rewriteLinks(text, "Unsorted/Sailor.md", "W/NPCs/Sailor.md", moved, &changes);
    CHECK(out.find("[port](../Places/Port%20Town.md)") != std::string::npos);
    CHECK(out.find("![[W/NPCs/map.png]]") != std::string::npos);
}

TEST(reorganize_apply_and_undo) {
    const fs::path root = "test_reorganize_apply";
    fs::remove_all(root);
    fs::remove_all("test_reorganize_backups");
    fs::create_directories(root / ".obsidian");
    write(root / "W/NPCs/Old.md", npc());
    write(root / "W/NPCs/Old2.md", npc());
    write(root / "Unsorted/Sailor.md", npc() + "![[map.png]] [[W/Places/Port]]\n");
    write(root / "Unsorted/map.png", "PNG");
    write(root / "Unsorted/shared.png", "PNG");
    write(root / "Unsorted/Other.md", "![[shared.png]] [[Unsorted/Sailor]]\n");
    write(root / "Index.md", "[[Unsorted/Sailor]]\n");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    std::vector<dnd::PlannedMove> plan = {{"Unsorted/Sailor.md", "W/NPCs/Sailor.md", "npc", "", false, "world"},
                                          {"Unsorted/Other.md", "", "untagged", "", true, ""}};
    const auto result = dnd::applyReorganization(vault, plan, "test_reorganize_backups");
    CHECK(result.errors.empty());
    CHECK(result.moved == 1 && result.attachmentsMoved == 1); // map.png is only used by Sailor
    CHECK(fs::exists(root / "W/NPCs/Sailor.md") && !fs::exists(root / "Unsorted/Sailor.md"));
    CHECK(fs::exists(root / "W/NPCs/map.png") && fs::exists(root / "Unsorted/shared.png"));
    CHECK(dnd::readFile((root / "Index.md").string()).value_or("") == "[[W/NPCs/Sailor]]\n");
    CHECK(dnd::readFile((root / "Unsorted/Other.md").string()).value_or("").find("[[W/NPCs/Sailor]]") !=
          std::string::npos);
    CHECK(dnd::listReorganizations("test_reorganize_backups").size() == 1);
    CHECK(dnd::reorganizationSize(result.logDir) == 2); // the note and its attachment

    const auto undo = dnd::undoReorganization(root.string(), result.logDir);
    CHECK(undo.errors.empty());
    CHECK(fs::exists(root / "Unsorted/Sailor.md") && fs::exists(root / "Unsorted/map.png"));
    CHECK(!fs::exists(root / "W/NPCs/Sailor.md"));
    CHECK(dnd::readFile((root / "Index.md").string()).value_or("") == "[[Unsorted/Sailor]]\n");
    CHECK(dnd::listReorganizations("test_reorganize_backups").empty());
    CHECK(!dnd::undoReorganization(root.string(), result.logDir).errors.empty()); // only once
}
