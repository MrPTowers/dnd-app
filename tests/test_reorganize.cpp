#include "test_framework.h"

#include "core/reorganize.h"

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

    options.includedFolders = {""}; // the vault root only
    const auto rootMoves = dnd::planReorganization(vault, options);
    CHECK(rootMoves.size() == 1 && rootMoves[0].from == "Loose.md");
}
