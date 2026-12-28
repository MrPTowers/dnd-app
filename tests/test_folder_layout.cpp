#include "test_framework.h"

#include "core/folder_layout.h"
#include "core/reorganize.h"
#include "core/storage.h"
#include "core/world_settings.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void note(const fs::path& path, const std::string& tag, const std::string& rest = "", const std::string& body = "") {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << "---\ntags:\n  - " << tag << "\n" << rest << "---\n" << body;
}

std::string to(const std::vector<dnd::PlannedMove>& plan, const std::string& from) {
    for (const auto& m : plan)
        if (m.from == from) return m.to;
    return "-";
}
} // namespace

TEST(world_settings_kept) {
    CHECK(dnd::worldSettingsPath("W") == "W/DnD Toolbox/World.json");
    CHECK(dnd::worldSettingsPath("") == "DnD Toolbox/World.json");
    CHECK(!dnd::parseWorldSettings("").noteIds && !dnd::parseWorldSettings("[1]").noteIds);
    auto s = dnd::parseWorldSettings("{\"noteIds\":false,\"newer\":{\"a\":1},\"folders\":{\"npc\":\"*\","
                                     "\"god\":\"/Lore/Gods/\",\"item\":\"../x\",\"shop\":3}}");
    CHECK(s.folders == (std::map<std::string, std::string>{{"npc", "*"}, {"god", "Lore/Gods"}}));
    s.noteIds = true;
    const std::string text = dnd::serializeWorldSettings(s);
    const auto back = dnd::parseWorldSettings(text);
    CHECK(back.noteIds && back.folders == s.folders && text.find("newer") != std::string::npos);
}

TEST(folder_layout_nested) {
    const fs::path root = "test_folder_layout";
    fs::remove_all(root);
    const fs::path w = root / "W";
    note(w / "Places/Northlands/Northlands.md", "landmass");
    note(w / "Places/Northlands/Nations/Adria.md", "nation");
    note(w / "Places/Northlands/Nations/Adria/Port.md", "settlement", "nation: \"[[Adria]]\"\n");
    note(w / "Places/Northlands/Nations/Adria/Elford.md", "settlement");
    note(w / "Places/Far.md", "settlement");
    note(w / "Places/Loose.md", "settlement", "landmass: Northland\n"); // spelled nearly right
    note(w / "Places/New.md", "region", "landmass: \"[[Southlands]]\"\n");
    note(w / "Stuff/Docks.md", "district", "settlement: \"[[Port]]\"\n");
    note(w / "Stuff/Inn.md", "building", "district: \"[[Docks]]\"\n");
    note(w / "Stuff/Hut.md", "building");
    note(w / "World Lore/Shops/Smithy.md", "shop", "settlement: City\nlocation: \"[[Port]]\"\n");
    note(w / "World Lore/Shops/Cart.md", "shop", "settlement: Town\n");
    note(w / "Characters/NPCs/Bo.md", "npc", "location: \"[[Inn]]\"\n");
    note(w / "Characters/NPCs/Al.md", "npc", "", "Knows [[Port]] and [[Elford]], hates [[New]].");
    note(w / "Characters/NPCs/Cy.md", "npc");
    note(w / "Characters/NPCs/Northlands/Deep/Di.md", "npc", "location: \"[[Port]]\"\n");
    note(w / "Lore/Sun.md", "god");
    note(w / "Maps/Port map.md", "map", "", "```dnd-map\nmap: a.png\ntown: Port\n```\n");
    note(w / "Maps/World map.md", "dnd-toolbox/map");
    note(w / "Campaigns/C/Notes/Imp.md", "lore");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    dnd::ReorgOptions options;
    options.includedFolders = {"W"};
    options.scope = {"W", {"V", "W"}};
    options.folderRules = dnd::nestedLayoutRules();
    options.folderRules["god"] = "Lore/Powers";
    auto plan = dnd::planReorganization(vault, options);
    const std::string p = "W/Places/", n = p + "Northlands/";
    CHECK(to(plan, n + "Northlands.md") == "-" && to(plan, n + "Nations/Adria.md") == "-");
    CHECK(to(plan, n + "Nations/Adria/Port.md") == n + "Settlements/Port/Port.md"); // has places in it
    CHECK(to(plan, n + "Nations/Adria/Elford.md") == n + "Settlements/Elford.md");
    CHECK(to(plan, p + "Far.md") == p + "Settlements/Far.md");
    CHECK(to(plan, p + "Loose.md") == n + "Settlements/Loose.md");
    CHECK(to(plan, p + "New.md") == p + "Southlands/Regions/New.md");
    CHECK(to(plan, "W/Stuff/Docks.md") == n + "Settlements/Port/Districts/Docks.md");
    CHECK(to(plan, "W/Stuff/Inn.md") == n + "Settlements/Port/Buildings/Inn.md");
    CHECK(to(plan, "W/Stuff/Hut.md") == p + "Buildings/Hut.md");
    CHECK(to(plan, "W/World Lore/Shops/Smithy.md") == n + "Settlements/Port/Buildings/Smithy.md");
    CHECK(to(plan, "W/World Lore/Shops/Cart.md") == "-");
    CHECK(to(plan, "W/Characters/NPCs/Bo.md") == "W/Characters/NPCs/Northlands/Bo.md");
    CHECK(to(plan, "W/Characters/NPCs/Al.md") == "W/Characters/NPCs/Northlands/Al.md");
    CHECK(to(plan, "W/Characters/NPCs/Cy.md") == "-");
    CHECK(to(plan, "W/Characters/NPCs/Northlands/Deep/Di.md") == "-");
    CHECK(to(plan, "W/Lore/Sun.md") == "W/Lore/Powers/Sun.md");
    CHECK(to(plan, "W/Maps/Port map.md") == "W/Maps/Cities/Port map.md");
    CHECK(to(plan, "W/Maps/World map.md") == "W/Maps/World/World map.md");
    CHECK(to(plan, "W/Campaigns/C/Notes/Imp.md") == "-");

    // Moved and undone: every file as it was.
    const auto all = [&w] {
        std::map<std::string, std::string> files;
        for (const auto& f : fs::recursive_directory_iterator(w))
            if (f.is_regular_file()) files[f.path().generic_string()] = dnd::readFile(f.path().string()).value_or("");
        return files;
    };
    const auto before = all();
    const auto first = dnd::applyReorganization(vault, plan, (root / "backup").string());
    CHECK(all() != before && !first.logDir.empty());
    CHECK(dnd::undoReorganization(root.string(), first.logDir).errors.empty());
    CHECK(all() == before);
    fs::remove_all(root / "backup");
    vault.refresh();
    plan = dnd::planReorganization(vault, options);

    // Moved, and then there's nothing left to do.
    const auto done = dnd::applyReorganization(vault, plan, (root / "backup").string());
    CHECK(done.errors.empty() && done.moved == static_cast<int>(plan.size()));
    vault.refresh();
    plan = dnd::planReorganization(vault, options);
    CHECK(plan.empty());

    // New notes.
    dnd::FolderLayout layout(vault, options.scope, "W", options.folderRules);
    const auto* port = vault.resolve("Port");
    CHECK(layout.placeForNew("building", "Mill", port)->folder == n + "Settlements/Port/Buildings");
    CHECK(layout.placeForNew("shop", "Mill", vault.resolve("Inn"))->folder == n + "Settlements/Port/Buildings");
    CHECK(layout.placeForNew("shop", "Mill")->folder == "W/World Lore/Shops");
    CHECK(layout.placeForNew("settlement", "Ash", vault.resolve("New"))->folder == p + "Southlands/Settlements");
    CHECK(layout.placeForNew("landmass", "Isles")->folder == p + "Isles");
    CHECK(layout.placeForNew("map", "Port", port)->folder == "W/Maps/Cities");
    CHECK(layout.placeForNew("city-map", "Port")->folder == "W/Maps/Cities");
    CHECK(layout.placeForNew("map", "All")->folder == "W/Maps/World");
    CHECK(layout.placeForNew("technology", "Lens")->folder == "W/World Lore/Technology");
    CHECK(!layout.placeForNew("route", "Road"));

    // Towns that stay where they are.
    dnd::FolderLayout some(vault, options.scope, "W", {{"building", "*"}});
    CHECK(some.placeForNew("building", "Mill", port)->folder == n + "Settlements/Port/Buildings");
    CHECK(some.placeForNew("building", "Mill", vault.resolve("Far"))->folder == p + "Settlements/Far/Buildings");
    CHECK(!some.placeOf(*port));
    fs::remove_all(root);
}
