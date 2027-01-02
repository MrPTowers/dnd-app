#include "core/tag_index.h"

#include "core/text.h"
#include "core/vault.h"

#include <algorithm>
#include <set>

namespace dnd {

namespace {

bool inTemplates(const std::string& folder) { return folder == "Templates" || folder.rfind("Templates/", 0) == 0; }

std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start < s.size()) {
        std::size_t end = s.find('\n', start);
        if (end == std::string::npos) end = s.size();
        std::string l = s.substr(start, end - start);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        out.push_back(std::move(l));
        start = end + 1;
    }
    return out;
}

bool isAppTag(const std::string& lowerTag) { return lowerTag.rfind("dnd-toolbox/", 0) == 0; }

// A line the app writes under a tag (not part of its meaning).
bool generatedLine(const std::string& t) {
    return t.rfind("**Template:**", 0) == 0 || t.rfind("**Notes:**", 0) == 0 || t.rfind('>', 0) == 0;
}

struct Parsed {
    std::vector<std::string> head;               // lines above the first "## "
    std::vector<std::string> order;              // lowercase tags, as listed
    std::map<std::string, std::string> spelling; // lowercase -> as written in the heading
    std::map<std::string, std::string> meaning;  // lowercase -> meaning text
};

Parsed parse(const std::string& text) {
    Parsed p;
    bool inBody = false;
    std::string current;
    std::vector<std::string> lines;
    const auto flush = [&] {
        if (current.empty()) return;
        while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();
        while (!lines.empty() && trim(lines.front()).empty()) lines.erase(lines.begin());
        std::string m;
        for (const auto& l : lines) m += (m.empty() ? "" : "\n") + l;
        p.meaning[current] = m;
        lines.clear();
        current.clear();
    };
    for (const auto& line : splitLines(text)) {
        const std::string t = trim(line);
        if (t.rfind("## ", 0) == 0) {
            flush();
            inBody = true;
            continue;
        }
        if (!inBody) {
            p.head.push_back(line);
            continue;
        }
        if (t.rfind("### ", 0) == 0) {
            flush();
            const std::string tag = trim(t.substr(4));
            const std::string key = toLower(tag.rfind('#', 0) == 0 ? tag.substr(1) : tag);
            if (key.empty() || p.meaning.count(key)) continue;
            current = key;
            p.order.push_back(key);
            p.spelling[key] = tag.rfind('#', 0) == 0 ? tag.substr(1) : tag;
            continue;
        }
        if (!current.empty() && !generatedLine(t)) lines.push_back(line);
    }
    flush();
    while (!p.head.empty() && trim(p.head.back()).empty()) p.head.pop_back();
    return p;
}

// The notes' tags and the templates' type tags (a type with no notes yet still has a meaning), sorted.
std::vector<std::string> allTags(const VaultTags& tags) {
    std::set<std::string> all;
    for (const auto& [key, count] : tags.counts) all.insert(key);
    for (const auto& [key, title] : tags.templates) all.insert(key);
    return {all.begin(), all.end()};
}

} // namespace

VaultTags collectVaultTags(const VaultIndex& vault) {
    VaultTags out;
    for (const auto& n : vault.notes()) {
        if (n.path == kTagIndexPath || n.path.rfind('.', 0) == 0) continue;
        if (inTemplates(n.folder)) {
            if (!n.tags.empty() && n.propertyTags > 0) {
                const std::string key = toLower(n.tags.front());
                if (!out.templates.count(key)) out.templates[key] = n.title;
            }
            continue;
        }
        std::set<std::string> seen;
        for (int i = 0; i < n.propertyTags && i < static_cast<int>(n.tags.size()); ++i) {
            const std::string key = toLower(n.tags[static_cast<std::size_t>(i)]);
            if (key.empty() || !seen.insert(key).second) continue;
            ++out.counts[key];
            out.spelling.emplace(key, n.tags[static_cast<std::size_t>(i)]);
        }
    }
    return out;
}

std::string defaultTagMeaning(const std::string& tag) {
    static const std::map<std::string, std::string> meanings = {
        {"npc", "A non-player character."},
        {"pc", "A player character (one note per PC, per campaign)."},
        {"god", "A deity or divine power."},
        {"group", "An organization, faction, order or adventuring party."},
        {"nation", "A country or realm with its own rule."},
        {"landmass", "A continent or island chain (or a group of planes), holding regions and nations."},
        {"region", "A geographic area within a landmass."},
        {"settlement", "A city, town or village."},
        {"building", "A building in a settlement: an inn, a temple, a shop."},
        {"district", "A part of a settlement."},
        {"landmark", "A place on its own: a ruin, a dungeon, a tower, a shrine."},
        {"natural-feature", "A river, lake, forest, mountain range or sea."},
        {"creature", "A monster or beast of the world."},
        {"field", "A field of study or invention (Magic, Industry...)."},
        {"technology", "An invention or material."},
        {"invention-lore", "Any field or technology note."},
        {"dnd/session", "A session's notes."},
        {"utility", "DM tools and prep: lists, calendars, session prep."},
        {"hub", "An index note that gathers links to others."},
        {"lore", "World history and myth: the timeline, creation, the plot synopsis."},
        {"map", "A map note."},
        {"route", "A travel route between two places."},
        {"dnd-toolbox/route", "A route made on the Maps page."},
        {"dnd-toolbox/map", "A map note the app made."},
        {"dnd-toolbox/routes", "The note that links to every route and map note. The app keeps it."},
        {"dnd-toolbox/campaign", "A campaign note the app manages."},
        {"dnd-toolbox/quests", "A campaign's quest log."},
        {"dnd-toolbox/encounter", "An encounter saved by the app."},
        {"dnd-toolbox/generated", "Something generated by the app (an NPC, a place, a table roll)."},
        {"generated", "Something generated by the app (an NPC, a place, a table roll)."},
        {"dnd-toolbox/item", "An item saved from the Loot page."},
        {"item", "An item."},
        {"dnd-toolbox/loot", "A campaign's loot log."},
        {"dnd-toolbox/minis", "A TaleSpire miniatures list."},
        {"talespire", "A TaleSpire note."},
        {"dnd-toolbox/monster", "A homebrew monster made in the app."},
        {"dnd-toolbox/party", "A party member note the app manages."},
        {"dnd-toolbox/reference", "A rules or reference entry saved from the Reference page."},
        {"dnd-toolbox/shop", "A shop saved from the Shops page."},
        {"shop", "A shop and its stock."},
        {"dnd-toolbox/slab", "A TaleSpire slab saved by the app."},
        {"slab", "A TaleSpire slab."},
        {"dnd-toolbox/table", "A random table saved by the app."},
        {"table", "A random table."},
    };
    const auto it = meanings.find(toLower(tag));
    return it == meanings.end() ? "" : it->second;
}

std::string tagIndexText(const std::string& existing, const VaultTags& tags, bool addNew) {
    Parsed p = parse(existing);
    if (existing.empty() || p.head.empty())
        p.head = {"# Tags", "",
                  "Every tag in this vault and what it means. Edit the meanings: DnD Toolbox keeps the note counts up "
                  "to date and adds new tags from Settings > Vault health."};
    std::vector<std::string> all = p.order;
    if (addNew || existing.empty())
        for (const auto& key : allTags(tags))
            if (!p.meaning.count(key)) {
                all.push_back(key);
                p.meaning[key] = defaultTagMeaning(key);
                p.spelling[key] = tags.spelling.count(key) ? tags.spelling.at(key) : key;
            }

    // Grouped, each group sorted by name.
    std::vector<std::string> types, other, app;
    for (const auto& key : all) (isAppTag(key) ? app : tags.templates.count(key) ? types : other).push_back(key);
    for (auto* g : {&types, &other, &app}) std::sort(g->begin(), g->end());

    std::string out;
    for (const auto& l : p.head) out += l + "\n";
    const auto entry = [&](const std::string& key) {
        const std::string name = p.spelling[key];
        const auto c = tags.counts.find(key);
        const int count = c == tags.counts.end() ? 0 : c->second;
        out += "\n### " + name + "\n\n";
        if (!p.meaning[key].empty()) out += p.meaning[key] + "\n\n";
        if (const auto t = tags.templates.find(key); t != tags.templates.end())
            out += "**Template:** [[" + t->second + "]] \xc2\xb7 ";
        out += "**Notes:** " + std::to_string(count) + (count == 0 ? " (unused)" : "") + "\n\n";
        out += "> [!example]- Notes tagged `" + name + "`\n> ```query\n> tag:#" + name + "\n> ```\n";
    };
    const auto group = [&](const char* title, const std::vector<std::string>& keys) {
        if (keys.empty()) return;
        out += std::string("\n## ") + title + "\n";
        for (const auto& k : keys) entry(k);
    };
    group("Note types", types);
    group("Other tags", other);
    group("DnD Toolbox tags", app);
    return out;
}

std::vector<std::string> tagsMissingFromIndex(const std::string& existing, const VaultTags& tags) {
    const Parsed p = parse(existing);
    std::vector<std::string> out;
    for (const auto& key : allTags(tags))
        if (!p.meaning.count(key)) out.push_back(tags.spelling.count(key) ? tags.spelling.at(key) : key);
    return out;
}

} // namespace dnd
