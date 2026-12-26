#include "core/vault_health.h"

#include "core/markdown_table.h"
#include "core/note.h"
#include "core/tag_index.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace dnd {

namespace {
bool inTemplates(const std::string& folder) { return folder == "Templates" || folder.rfind("Templates/", 0) == 0; }

bool appData(const std::string& path) {
    return path.rfind("DnD Toolbox/", 0) == 0 || path.find("/DnD Toolbox/") != std::string::npos;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Headings compared on letters and digits only ("Likes:" == "likes").
std::string headingKey(const std::string& text) {
    std::string out;
    for (const unsigned char c : text)
        if (std::isalnum(c) || c >= 0x80) out += static_cast<char>(std::tolower(c));
    return out;
}

bool hasTag(const VaultNote& n, const std::string& tag) {
    return std::any_of(n.tags.begin(), n.tags.end(), [&](const std::string& t) { return lower(t) == tag; });
}

struct TypeTemplate {
    std::string path, tag;
    std::vector<std::string> properties; // keys, in order
    std::vector<std::string> sections;   // "## " headings, in order
};

TypeTemplate readTemplate(const VaultNote& n, const std::string& text) {
    TypeTemplate t{n.path, lower(n.tags.front()), {}, {}};
    const Note parsed = Note::parse(text);
    for (const auto& p : parsed.properties())
        if (!p.key.empty() && p.key != "dnd-toolbox-template") t.properties.push_back(p.key);
    for (const auto& h : markdownHeadings(parsed.body))
        if (h.level == 2 && h.text.find("<%") == std::string::npos && !headingKey(h.text).empty())
            t.sections.push_back(h.text);
    return t;
}

std::vector<std::string> missingParts(const TypeTemplate& t, const std::string& text) {
    const Note note = Note::parse(text);
    std::vector<std::string> out;
    for (const auto& key : t.properties)
        if (!note.has(key)) out.push_back("property: " + key);
    std::set<std::string> have;
    for (const auto& h : markdownHeadings(note.body)) have.insert(headingKey(h.text));
    for (const auto& s : t.sections)
        if (!have.count(headingKey(s))) out.push_back("section: " + s);
    return out;
}

// Names every campaign has on purpose (each campaign's own Campaign, Session Prep, ... notes).
const std::set<std::string>& expectedSameNames() {
    static const std::set<std::string> names = {"campaign", "session prep", "future plans", "quests",
                                                "readme",   "index",        "untitled"};
    return names;
}
} // namespace

const char* healthKindName(HealthKind kind) {
    switch (kind) {
    case HealthKind::Template: return "Notes that don't match their template";
    case HealthKind::MissingTag: return "Notes missing their folder's tag";
    case HealthKind::BrokenLink: return "Broken links";
    case HealthKind::SameName: return "Notes with the same name";
    case HealthKind::TemplateText: return "Template text left in a note";
    case HealthKind::TagIndex: return "Tags missing from the tag index";
    }
    return "";
}

std::vector<HealthIssue> checkVaultHealth(const VaultIndex& vault) {
    std::vector<HealthIssue> out;
    // The type templates, by their first tag.
    std::map<std::string, TypeTemplate> templates;
    for (const auto& n : vault.notes()) {
        if (!inTemplates(n.folder) || n.tags.empty()) continue;
        if (const auto text = vault.text(n.path)) templates.emplace(lower(n.tags.front()), readTemplate(n, *text));
    }
    const auto typeOf = [&](const VaultNote& n) -> const TypeTemplate* {
        const bool shop = hasTag(n, "shop"); // has parts of its own, not a building's
        for (const auto& t : n.tags) {
            if (shop && lower(t) == "building") continue;
            if (const auto it = templates.find(lower(t)); it != templates.end()) return &it->second;
        }
        return nullptr;
    };

    // Most notes in a folder carry one type: the others there (not the folder's own index note, not another type)
    // are missing that tag.
    std::map<std::string, std::vector<const VaultNote*>> byFolder;
    for (const auto& n : vault.notes())
        if (!inTemplates(n.folder) && !appData(n.path)) byFolder[n.folder].push_back(&n);
    std::map<std::string, const TypeTemplate*> folderType;
    const auto folderIndex = [](const VaultNote& n) {
        return lower(n.title) == lower(n.folder.substr(n.folder.find_last_of('/') + 1));
    };
    for (const auto& [folder, notes] : byFolder) {
        std::map<std::string, int> counts;
        int size = 0;
        for (const auto* n : notes) {
            if (folderIndex(*n)) continue;
            ++size;
            if (const auto* t = typeOf(*n)) ++counts[t->tag];
        }
        if (folder.empty() || size < 3) continue;
        for (const auto& [tag, count] : counts)
            if (count * 4 >= size * 3) folderType[folder] = &templates.at(tag); // three in four
    }

    std::map<std::string, std::vector<std::string>> byTitle;
    for (const auto& n : vault.notes()) {
        if (inTemplates(n.folder) || appData(n.path)) continue;
        const auto text = vault.text(n.path);
        if (!text) continue;
        const TypeTemplate* type = typeOf(n);
        if (!type)
            if (const auto it = folderType.find(n.folder); it != folderType.end()) {
                if (!folderIndex(n) && !hasTag(n, it->second->tag)) {
                    HealthIssue issue{HealthKind::MissingTag, n.path, it->second->path, {}, {}, it->second->tag};
                    issue.missing = missingParts(*it->second, *text);
                    out.push_back(std::move(issue));
                }
            }
        if (type)
            if (auto missing = missingParts(*type, *text); !missing.empty())
                out.push_back({HealthKind::Template, n.path, type->path, std::move(missing), {}, ""});

        std::vector<std::string> broken;
        for (const auto& l : n.links) {
            const std::string target = trim(l.target);
            if (target.empty()) continue;
            const auto dot = target.find_last_of('.');
            const bool file =
                dot != std::string::npos && dot + 5 >= target.size() && lower(target.substr(dot)) != ".md";
            if (file ? vault.resolveAttachment(target, n.path).empty() : vault.resolve(target, n.path) == nullptr)
                if (std::find(broken.begin(), broken.end(), target) == broken.end()) broken.push_back(target);
        }
        // Places on its maps. A route's stops are named in its text too.
        for (const auto& l : n.blockLinks) {
            if (l.place == LinkPlace::Route) continue;
            const bool found = l.kind == LinkKind::BattleMap ? fileStamp(vault.absolutePath(l.target)).exists
                               : l.kind == LinkKind::Note    ? vault.follow(l, n.path) != nullptr
                                                             : !vault.resolveAttachment(l.target, n.path).empty() ||
                                                                vault.mapFile(l.target) != nullptr;
            if (!found && std::find(broken.begin(), broken.end(), l.target) == broken.end()) broken.push_back(l.target);
        }
        if (!broken.empty()) out.push_back({HealthKind::BrokenLink, n.path, "", std::move(broken), {}, ""});

        if (text->find("{{") != std::string::npos || text->find("<%") != std::string::npos) {
            std::vector<std::string> found;
            for (const char* open : {"{{", "<%"})
                for (auto pos = text->find(open); pos != std::string::npos; pos = text->find(open, pos + 2)) {
                    const auto close = text->find(open[0] == '{' ? "}}" : "%>", pos);
                    if (close == std::string::npos || close - pos > 60) continue;
                    found.push_back(text->substr(pos, close + 2 - pos));
                }
            if (!found.empty()) out.push_back({HealthKind::TemplateText, n.path, "", std::move(found), {}, ""});
        }

        if (!hasTag(n, "dnd/session") && !expectedSameNames().count(lower(n.title)))
            byTitle[lower(n.title)].push_back(n.path);
    }
    for (const auto& [title, paths] : byTitle) {
        if (paths.size() < 2) continue;
        for (const auto& p : paths) {
            HealthIssue issue{HealthKind::SameName, p, "", {}, {}, ""};
            for (const auto& o : paths)
                if (o != p) issue.others.push_back(o);
            out.push_back(std::move(issue));
        }
    }
    // Tags.md (#526): the tags it doesn't list yet (all of them when there's no index).
    {
        const VaultTags tags = collectVaultTags(vault);
        const std::string index = vault.text(kTagIndexPath).value_or("");
        if (auto missing = tagsMissingFromIndex(index, tags); !missing.empty())
            out.push_back({HealthKind::TagIndex, kTagIndexPath, "", std::move(missing), {}, ""});
    }
    std::stable_sort(out.begin(), out.end(), [](const HealthIssue& a, const HealthIssue& b) {
        return a.kind != b.kind ? a.kind < b.kind : a.path < b.path;
    });
    return out;
}

std::string fixNoteHealth(const std::string& noteText, const std::string& templateText, const std::string& tag) {
    Note note = Note::parse(noteText);
    const Note tpl = Note::parse(templateText);
    for (const auto& p : tpl.properties()) {
        if (p.key.empty() || p.key == "dnd-toolbox-template" || note.has(p.key)) continue;
        if (p.kind == NoteProperty::Kind::List)
            note.setList(p.key, p.key == "tags" ? p.items : std::vector<std::string>{});
        else
            note.set(p.key, "");
    }
    if (!tag.empty()) {
        auto tags = note.getList("tags");
        if (std::none_of(tags.begin(), tags.end(), [&](const std::string& t) { return lower(t) == lower(tag); })) {
            tags.push_back(tag);
            note.setList("tags", tags);
        }
    }
    std::set<std::string> have;
    for (const auto& h : markdownHeadings(note.body)) have.insert(headingKey(h.text));
    std::string added;
    for (const auto& h : markdownHeadings(tpl.body))
        if (h.level == 2 && h.text.find("<%") == std::string::npos && !headingKey(h.text).empty() &&
            !have.count(headingKey(h.text)))
            added += "\n## " + h.text + "\n\n";
    if (!added.empty()) {
        if (!note.body.empty() && note.body.back() != '\n') note.body += '\n';
        note.body += added;
    }
    const std::string out = note.serialize();
    return out;
}

} // namespace dnd
