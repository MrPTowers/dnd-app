#include "core/note_picker.h"

#include "core/note.h"
#include "core/note_templates.h"
#include "core/reorganize.h"
#include "core/statblock.h"
#include "core/text.h"

#include <algorithm>
#include <map>

namespace dnd {

namespace {

bool blankValue(const std::string& value) { return value.find_first_not_of(" \t\"'[]") == std::string::npos; }

bool isTemplate(const VaultNote& n) { return n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0; }

} // namespace

std::vector<NotePick> notePicks(const VaultIndex& vault, const WorldScope& scope, const std::vector<std::string>& types,
                                const std::set<std::string>& placed) {
    std::vector<NotePick> out;
    std::map<std::string, int> called;
    for (const VaultNote& n : vault.notes()) {
        if (isProtectedFolder(n.folder)) continue;
        NotePick pick;
        pick.path = n.path;
        pick.title = n.title;
        pick.where = n.folder;
        if (!scope.has(n.path))
            pick.group = NotePick::Group::OtherWorld;
        else if (const auto type = std::find(types.begin(), types.end(), FolderLayout::typeOf(n));
                 type != types.end()) {
            pick.group = placed.count(n.path) ? NotePick::Group::Placed : NotePick::Group::Fits;
            if (pick.group == NotePick::Group::Fits) pick.type = static_cast<int>(type - types.begin());
        }
        ++called[toLower(n.title)];
        out.push_back(std::move(pick));
    }
    for (NotePick& p : out)
        if (p.group != NotePick::Group::OtherWorld && called[toLower(p.title)] < 2) p.where.clear();
    std::vector<std::pair<std::string, std::size_t>> keys;
    for (std::size_t i = 0; i < out.size(); ++i)
        keys.emplace_back(std::to_string(static_cast<int>(out[i].group)) + std::to_string(out[i].type) +
                              toLower(out[i].title) + '\n' + out[i].path,
                          i);
    std::sort(keys.begin(), keys.end());
    std::vector<NotePick> sorted;
    sorted.reserve(out.size());
    for (const auto& key : keys) sorted.push_back(std::move(out[key.second]));
    return sorted;
}

std::vector<std::size_t> searchPicks(const std::vector<NotePick>& picks, const std::string& query) {
    const std::string wanted = toLower(trim(query));
    std::vector<std::size_t> out;
    for (std::size_t from = 0; from < picks.size();) { // group by group
        std::vector<std::size_t> later;
        std::size_t i = from;
        for (; i < picks.size() && picks[i].sameList(picks[from]); ++i) {
            const auto at = toLower(picks[i].title).find(wanted);
            if (at == 0)
                out.push_back(i);
            else if (at != std::string::npos)
                later.push_back(i);
        }
        out.insert(out.end(), later.begin(), later.end());
        from = i;
    }
    return out;
}

const VaultNote* templateOfType(const VaultIndex& vault, const std::string& type) {
    const VaultNote* found = nullptr;
    for (const VaultNote& n : vault.notes()) {
        if (!isTemplate(n) || type.empty() || FolderLayout::typeOf(n) != type) continue;
        const bool own = !n.tags.empty() && equalsIgnoreCase(n.tags.front(), type);
        if (!found || own) found = &n;
        if (own) break;
    }
    return found;
}

std::vector<std::string> typesAround(const std::string& type) {
    if (type == "building" || type == "shop") return {"settlement", "district"};
    if (type == "district") return {"settlement"};
    if (type == "npc") return {"settlement", "building", "district", "landmark", "region", "nation"};
    if (type == "settlement") return {"nation", "region", "landmass"};
    if (type == "landmark" || type == "natural-feature") return {"region", "nation", "landmass"};
    if (type == "nation" || type == "region") return {"landmass"};
    if (type == "group") return {"nation"};
    return {};
}

std::string putNoteIn(const VaultIndex& vault, FolderLayout& layout, const std::string& type, const std::string& text,
                      const VaultNote* at) {
    const auto around = typesAround(type);
    const std::string in = at ? FolderLayout::typeOf(*at) : "";
    if (!std::count(around.begin(), around.end(), in)) return text;
    Note note = Note::parse(text);
    const auto put = [&note](const std::string& key, const std::string& target) {
        if (!target.empty() && blankValue(note.get(key, ""))) note.set(key, "[[" + target + "]]");
    };
    if (type == "npc" || type == "shop")
        put("location", vault.linkName(*at));
    else {
        put(in, vault.linkName(*at));
        if (in == "district")
            if (const VaultNote* town = layout.settlementOf(*at)) put("settlement", vault.linkName(*town));
    }
    if (note.has("landmass")) put("landmass", layout.landmassOf(*at));
    return note.serialize();
}

std::string newNoteText(const VaultIndex& vault, FolderLayout& layout, const std::string& type,
                        const std::string& title, const std::string& date, const VaultNote* at) {
    std::string text;
    if (const VaultNote* own = templateOfType(vault, type))
        text = vault.text(own->path).value_or("");
    else if (const NoteTemplateType* known = noteTemplateType(type))
        text = improveNoteTemplate(*known, "");
    else {
        if (type == "shop")
            text = "---\ntags:\n  - shop\n  - building\n---\n";
        else if (!type.empty())
            text = "---\ntags:\n  - " + type + "\n---\n";
        text += "# {{title}}\n";
    }
    return putNoteIn(vault, layout, type, applyTemplate(text, title, date), at);
}

std::string newLinkName(const VaultIndex& vault, const std::string& path) {
    const std::string name = path.size() > 3 ? path.substr(0, path.size() - 3) : path; // without ".md"
    const std::string title = name.substr(name.rfind('/') + 1);
    return vault.resolve(title) ? name : title;
}

} // namespace dnd
