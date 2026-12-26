#include "core/note_move.h"

#include "core/campaign.h" // safeNoteName
#include "core/text.h"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace dnd {

namespace {

std::string parentOf(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}
std::string lastPart(const std::string& path) { return path.substr(path.rfind('/') + 1); }
std::string joined(const std::string& folder, const std::string& name) {
    return folder.empty() ? name : folder + "/" + name;
}
bool inside(const std::string& path, const std::string& folder) {
    return path == folder || path.rfind(folder + "/", 0) == 0;
}

} // namespace

std::string ownFolderOf(const VaultIndex& vault, const VaultNote& note) {
    const std::string own = !note.folder.empty() && equalsIgnoreCase(lastPart(note.folder), note.title)
                                ? note.folder
                                : joined(note.folder, note.title);
    std::error_code ec;
    const fs::path root = fs::u8path(vault.root());
    if (!fs::is_directory(root / fs::u8path(own), ec)) return "";
    for (const auto& f : fs::recursive_directory_iterator(root / fs::u8path(own), ec)) {
        const std::string name = f.path().filename().u8string();
        if (f.is_directory(ec) && (name == "DnD Toolbox" || name == ".obsidian" || name == "Campaigns")) return "";
    }
    return ec ? "" : own;
}

std::string folderAround(const VaultIndex& vault, const VaultNote& note, bool withFolder) {
    const std::string own = withFolder ? ownFolderOf(vault, note) : "";
    return own.empty() || own != note.folder ? note.folder : parentOf(own);
}

NoteMovePlan planNoteMove(const VaultIndex& vault, const VaultNote& note, const std::string& name,
                          const std::string& folder, bool withFolder) {
    NoteMovePlan plan;
    const std::string title = safeNoteName(name), own = withFolder ? ownFolderOf(vault, note) : "";
    const fs::path root = fs::u8path(vault.root());
    const std::string newOwn = own.empty() ? "" : joined(folder, title);
    plan.to = joined(!own.empty() && own == note.folder ? newOwn : folder, title + ".md");
    if (trim(name).empty()) plan.problem = "It needs a name.";
    if (plan.to == note.path) plan.problem = "Nothing changes yet.";
    if (!own.empty() && inside(folder, own)) plan.problem = "Its own folder can't go inside itself.";
    if (!plan.problem.empty()) return plan;

    const auto taken = [&root](const std::string& from, const std::string& to) {
        std::error_code ec;
        const fs::path b = root / fs::u8path(to);
        return fs::exists(b, ec) && !(equalsIgnoreCase(from, to) && fs::equivalent(root / fs::u8path(from), b, ec));
    };
    if (taken(note.path, plan.to)) plan.problem = "There's a note with that name in that folder already.";
    if (!own.empty() && newOwn != own && taken(own, newOwn)) plan.problem = "There's a folder with that name already.";
    if (!plan.problem.empty()) return plan;

    plan.moves.push_back({note.path, plan.to, "", "", false, ""});
    if (own.empty() || newOwn == own) return plan;
    plan.leaves = own;
    std::error_code ec;
    for (const auto& f : fs::recursive_directory_iterator(root / fs::u8path(own), ec)) {
        if (!f.is_regular_file(ec)) continue;
        const std::string rest = f.path().lexically_relative(root / fs::u8path(own)).generic_u8string();
        const std::string from = joined(own, rest);
        if (from != note.path) plan.moves.push_back({from, joined(newOwn, rest), "", "", false, ""});
    }
    if (ec) plan.problem = "Its folder can't be read: " + ec.message();
    return plan;
}

ReorgResult moveNote(const VaultIndex& vault, const NoteMovePlan& plan, const std::string& backupRoot) {
    ReorgResult result = applyReorganization(vault, plan.moves, backupRoot);
    if (plan.leaves.empty()) return result;
    std::error_code ec;
    const fs::path old = fs::u8path(vault.root()) / fs::u8path(plan.leaves);
    std::vector<fs::path> folders = {old};
    for (const auto& f : fs::recursive_directory_iterator(old, ec))
        if (f.is_directory(ec)) folders.push_back(f.path());
    std::sort(folders.begin(), folders.end(),
              [](const fs::path& a, const fs::path& b) { return a.native().size() > b.native().size(); });
    for (const fs::path& f : folders)
        if (fs::is_empty(f, ec) && !ec) fs::remove(f, ec);
    return result;
}

} // namespace dnd
