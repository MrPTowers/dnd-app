#include "test_framework.h"

#include "core/note_move.h"
#include "core/storage.h"

#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace {
void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
std::map<std::string, std::string> all(const fs::path& root) {
    std::map<std::string, std::string> files;
    for (const auto& f : fs::recursive_directory_iterator(root))
        files[f.path().generic_string()] = f.is_directory() ? "" : dnd::readFile(f.path().string()).value_or("");
    return files;
}
bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }
} // namespace

TEST(note_move) {
    const fs::path root = "test_note_move", backup = "test_note_move_backup";
    fs::remove_all(root);
    fs::remove_all(backup);
    write(root / "W/Towns/Port/Port.md", "The [[Inn]].\n");
    write(root / "W/Towns/Port/Buildings/Inn.md", "In [[Port]].\n");
    write(root / "W/Towns/Port/plan.canvas", "{}");
    write(root / "W/Towns/Ford.md", "By [[W/Towns/Port/Port|the port]].\n");
    write(root / "W/Towns/Mill.md", "");
    write(root / "W/Towns/Mill/Dock.md", "");
    write(root / "W/PCs/Ann.md", "---\ntags: [pc]\n---\n");
    const fs::path data = root / "W/Campaigns/C/DnD Toolbox";
    write(root / "W/Campaigns/C/C.md", "");
    write(data / "Campaign.md", "---\nname: C\n---\n");
    write(data / "Characters/Ann.json", "{\"name\": \"Ann\", \"pcNote\": \"Ann\", \"later\": [1]}");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    const auto& port = *vault.find("W/Towns/Port/Port.md");
    CHECK(dnd::ownFolderOf(vault, port) == "W/Towns/Port" && dnd::folderAround(vault, port, true) == "W/Towns");
    CHECK(dnd::folderAround(vault, port, false) == "W/Towns/Port");
    CHECK(dnd::ownFolderOf(vault, *vault.find("W/Towns/Mill.md")) == "W/Towns/Mill"); // beside it
    CHECK(dnd::ownFolderOf(vault, *vault.find("W/Towns/Ford.md")).empty());
    CHECK(dnd::ownFolderOf(vault, *vault.find("W/Campaigns/C/C.md")).empty()); // the campaign's

    // What can't be.
    CHECK(!dnd::planNoteMove(vault, port, "Port", "W/Towns", true).problem.empty());
    CHECK(!dnd::planNoteMove(vault, port, "Mill", "W/Towns", true).problem.empty());
    CHECK(!dnd::planNoteMove(vault, port, "Haven", "W/Towns/Port/Buildings", true).problem.empty());
    CHECK(!dnd::planNoteMove(vault, port, " ", "W/Towns", true).problem.empty());
    CHECK(!dnd::planNoteMove(vault, port, "Ford", "W/Towns", false).problem.empty());

    // A town with its folder, renamed and moved, and back.
    const auto before = all(root);
    auto plan = dnd::planNoteMove(vault, port, "Haven", "W/Cities", true);
    CHECK(plan.problem.empty() && plan.to == "W/Cities/Haven/Haven.md" && plan.moves.size() == 3);
    auto done = dnd::moveNote(vault, plan, backup.string());
    CHECK(done.errors.empty() && !fs::exists(root / "W/Towns/Port"));
    CHECK(fs::exists(root / "W/Cities/Haven/plan.canvas"));
    CHECK(has(*dnd::readFile((root / "W/Cities/Haven/Buildings/Inn.md").string()), "In [[Haven]]"));
    CHECK(has(*dnd::readFile((root / "W/Towns/Ford.md").string()), "Haven|the port]]"));
    CHECK(dnd::undoReorganization(root.string(), done.logDir).errors.empty());
    CHECK(all(root) == before);
    fs::remove_all(backup);

    // Only the note; and a character's note.
    vault.refresh();
    plan = dnd::planNoteMove(vault, *vault.find("W/Towns/Mill.md"), "Mill", "W/Cities", false);
    CHECK(plan.problem.empty() && plan.moves.size() == 1 && plan.to == "W/Cities/Mill.md");
    plan = dnd::planNoteMove(vault, *vault.find("W/PCs/Ann.md"), "Ann Vale", "W/PCs", true);
    done = dnd::moveNote(vault, plan, backup.string());
    const std::string ann = *dnd::readFile((data / "Characters/Ann.json").string());
    CHECK(done.errors.empty() && has(ann, "\"pcNote\": \"Ann Vale\"") && has(ann, "\"name\": \"Ann\"") &&
          has(ann, "later"));
    fs::remove_all(root);
    fs::remove_all(backup);
}
