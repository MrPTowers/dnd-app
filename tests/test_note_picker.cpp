#include "test_framework.h"

#include "core/note.h"
#include "core/note_picker.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void note(const fs::path& path, const std::string& tag, const std::string& rest = "") {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << "---\ntags:\n  - " << tag << "\n" << rest << "---\n";
}
} // namespace

TEST(note_picker) {
    const fs::path root = "test_note_picker";
    fs::remove_all(root);
    note(root / "W/Places/North/North.md", "landmass");
    note(root / "W/Places/North/Regions/Teeth.md", "region");
    note(root / "W/Places/North/Settlements/Port.md", "settlement");
    note(root / "W/Places/North/Settlements/Airport.md", "settlement");
    note(root / "W/Places/North/Settlements/Port/Districts/Docks.md", "district", "settlement: \"[[Port]]\"\n");
    note(root / "W/World Lore/Port.md", "drink");
    note(root / "V/Port.md", "settlement");
    note(root / "Templates/Template, Region.md", "region", "landmass:\nmood:\n");
    note(root / "W/DnD Toolbox/x.md", "settlement");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    const dnd::WorldScope scope{"W", {"V", "W"}};

    using Group = dnd::NotePick::Group;
    const auto picks = dnd::notePicks(vault, scope, {"settlement"}, {"W/Places/North/Settlements/Airport.md"});
    CHECK(picks.size() == 7);
    CHECK(picks[0].path == "W/Places/North/Settlements/Port.md" && picks[0].group == Group::Fits);
    CHECK(picks[0].where == "W/Places/North/Settlements"); // three are called Port
    CHECK(picks[1].title == "Airport" && picks[1].group == Group::Placed && picks[1].where.empty());
    CHECK(picks.back().path == "V/Port.md" && picks.back().group == Group::OtherWorld);
    const auto shown = dnd::searchPicks(picks, " port");
    CHECK(shown.size() == 4 && shown[0] == 0 && picks[shown[1]].title == "Airport" && shown[3] == 6);
    CHECK(dnd::searchPicks(picks, "").size() == 7 && dnd::searchPicks(picks, "zz").empty());

    dnd::FolderLayout layout(vault, scope, "W", dnd::nestedLayoutRules());
    const auto text = [&](const char* type, const char* at) {
        return dnd::Note::parse(dnd::newNoteText(vault, layout, type, "New", "2026-01-02", vault.find(at)));
    };
    const std::string town = "[[W/Places/North/Settlements/Port]]"; // not one of the others with its name
    auto n = text("building", "W/Places/North/Settlements/Port.md");
    CHECK(n.get("settlement", "") == town && n.tags().front() == "building" && !n.has("dnd-toolbox-template"));
    n = text("building", "W/Places/North/Settlements/Port/Districts/Docks.md");
    CHECK(n.get("district", "") == "[[Docks]]" && n.has("settlement"));
    n = text("shop", "W/Places/North/Settlements/Port.md");
    CHECK(n.get("location", "") == town && n.tags().size() == 2);
    n = text("landmark", "W/Places/North/Regions/Teeth.md");
    CHECK(n.get("region", "") == "[[Teeth]]" && n.get("landmass", "") == "[[North]]");
    n = text("region", "W/Places/North/North.md"); // the vault's own template
    CHECK(n.has("mood") && n.get("landmass", "") == "[[North]]");
    n = text("landmass", "W/Places/North/North.md"); // not in itself
    CHECK(n.get("landmass", "").empty());
    CHECK(dnd::newLinkName(vault, "W/Inns/Port.md") == "W/Inns/Port" && dnd::newLinkName(vault, "W/Inn.md") == "Inn");
    fs::remove_all(root);
}
