#include "core/routes_note.h"

#include "core/map_route.h"
#include "core/note.h"
#include "core/text.h"
#include "core/vault.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace dnd {

namespace {

// Whether a note has this tag in its properties. Templates and the app's backups don't count.
bool tagged(const VaultNote& n, const char* tag) {
    if (n.path.rfind('.', 0) == 0 || n.path.rfind("Templates/", 0) == 0) return false;
    const auto end =
        n.tags.begin() + std::min<std::ptrdiff_t>(n.propertyTags, static_cast<std::ptrdiff_t>(n.tags.size()));
    return std::any_of(n.tags.begin(), end, [&](const std::string& t) { return equalsIgnoreCase(t, tag); });
}

// A link to each note with this tag, by title.
std::vector<std::string> linksTo(const VaultIndex& vault, const char* tag, const std::string& path) {
    std::vector<std::pair<std::string, const VaultNote*>> all;
    for (const VaultNote& n : vault.notes())
        if (n.path != path && tagged(n, tag)) all.emplace_back(toLower(n.title) + "\n" + n.path, &n);
    std::sort(all.begin(), all.end());
    std::vector<std::string> out;
    out.reserve(all.size());
    for (const auto& [key, n] : all) {
        const std::string name = vault.linkName(*n);
        out.push_back("- [[" + name + (name == n->title ? "" : "|" + n->title) + "]]");
    }
    return out;
}

// "- [[Something]]" and nothing more: a line of the app's.
bool onlyLink(const std::string& line) {
    const std::string t = trim(line);
    return t.rfind("- [[", 0) == 0 && t.find("]]") == t.size() - 2;
}

} // namespace

std::string findRoutesNote(const VaultIndex& vault) {
    for (const VaultNote& n : vault.notes())
        if (tagged(n, kRoutesNoteTag)) return n.path;
    return "";
}

std::string routesNoteText(const std::string& existing, const VaultIndex& vault, const std::string& path) {
    const auto routes = linksTo(vault, "dnd-toolbox/route", path), maps = linksTo(vault, "dnd-toolbox/map", path);
    std::string out = existing;
    if (existing.empty()) {
        if (routes.empty() && maps.empty()) return "";
        Note note = Note::parse("");
        note.setList("tags", {kRoutesNoteTag});
        note.body = "Every route and map note. DnD Toolbox keeps the two lists up to date; the rest is yours.\n";
        out = note.serialize();
    }
    out = setNoteList(out, "Routes", routes, onlyLink);
    return setNoteList(out, "Maps", maps, onlyLink);
}

} // namespace dnd
