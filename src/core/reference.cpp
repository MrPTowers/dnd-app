#include "core/reference.h"
#include "core/json_util.h"

#include "core/bestiary.h"
#include "core/fivetools.h"
#include "core/note.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>

namespace dnd {

using nlohmann::json;

namespace {
// ---- Markdown export ----------------------------------------------------------------------

void nodesToMarkdown(const std::vector<EntryNode>& nodes, std::string& out, int depth) {
    for (const auto& n : nodes) {
        switch (n.kind) {
        case EntryNode::Kind::Paragraph: out += monsterPlainText(n.text) + "\n\n"; break;
        case EntryNode::Kind::Section:
            out += std::string(static_cast<std::size_t>(std::min(depth, 5)), '#') + " " + n.name + "\n\n";
            nodesToMarkdown(n.children, out, depth + 1);
            break;
        case EntryNode::Kind::List:
            for (const auto& c : n.children) {
                if (c.kind == EntryNode::Kind::Paragraph)
                    out += "- " + monsterPlainText(c.text) + "\n";
                else
                    nodesToMarkdown({c}, out, depth + 1);
            }
            out += "\n";
            break;
        case EntryNode::Kind::Table: {
            if (!n.caption.empty()) out += "**" + monsterPlainText(n.caption) + "**\n\n";
            std::size_t cols = n.columns.size();
            for (const auto& r : n.rows) cols = std::max(cols, r.size());
            if (cols == 0) break;
            out += "|";
            for (std::size_t c = 0; c < cols; ++c)
                out += " " + (c < n.columns.size() ? monsterPlainText(n.columns[c]) : "") + " |";
            out += "\n|";
            for (std::size_t c = 0; c < cols; ++c) out += " --- |";
            out += "\n";
            for (const auto& r : n.rows) {
                out += "|";
                for (std::size_t c = 0; c < cols; ++c) out += " " + (c < r.size() ? monsterPlainText(r[c]) : "") + " |";
                out += "\n";
            }
            out += "\n";
            break;
        }
        case EntryNode::Kind::Inset:
        case EntryNode::Kind::Quote: {
            std::string inner;
            nodesToMarkdown(n.children, inner, depth + 1);
            out += n.kind == EntryNode::Kind::Inset ? "> [!note] " + n.name + "\n" : std::string();
            std::size_t start = 0;
            while (start < inner.size()) {
                const auto nl = inner.find('\n', start);
                out += "> " + inner.substr(start, nl == std::string::npos ? std::string::npos : nl - start) + "\n";
                if (nl == std::string::npos) break;
                start = nl + 1;
            }
            if (n.kind == EntryNode::Kind::Quote && !n.text.empty()) out += "> - " + n.text + "\n";
            out += "\n";
            break;
        }
        }
    }
}

} // namespace

int tableDie(const EntryNode& table) {
    if (table.kind != EntryNode::Kind::Table || table.columns.empty()) return 0;
    std::string head = toLower(monsterPlainText(table.columns[0]));
    head.erase(std::remove(head.begin(), head.end(), ' '), head.end());
    const auto d = head.find('d');
    if (d == std::string::npos || d + 1 >= head.size()) return 0;
    if (d > 0 && head.substr(0, d) != "1") return 0;
    try {
        return std::stoi(head.substr(d + 1));
    } catch (...) {
        return 0;
    }
}

int tableRowForRoll(const EntryNode& table, int roll) {
    auto value = [](const std::string& t) {
        const std::string v = trim(t);
        if (v.empty() || !std::isdigit(static_cast<unsigned char>(v[0]))) return -1;
        const int n = std::stoi(v);
        return n == 0 && v.size() >= 2 ? 100 : n; // "00" = 100
    };
    for (std::size_t i = 0; i < table.rows.size(); ++i) {
        if (table.rows[i].empty()) continue;
        std::string cell = monsterPlainText(table.rows[i][0]);
        for (std::size_t pos; (pos = cell.find("\xe2\x80\x93")) != std::string::npos;)
            cell.replace(pos, 3, "-"); // en dash
        const auto dash = cell.find('-');
        const int lo = value(dash == std::string::npos ? cell : cell.substr(0, dash));
        const int hi = dash == std::string::npos ? lo : value(cell.substr(dash + 1));
        if (lo >= 0 && roll >= lo && roll <= (hi >= 0 ? hi : lo)) return static_cast<int>(i);
    }
    return -1;
}

const char* refKindName(RefKind kind) {
    static const char* names[] = {"Spells",   "Items",       "Monsters",       "Conditions", "Diseases",
                                  "Statuses", "Actions",     "Rules",          "Races",      "Classes",
                                  "Feats",    "Backgrounds", "Quick reference"};
    return names[static_cast<int>(kind)];
}

const char* refKindSingular(RefKind kind) {
    static const char* names[] = {"spell", "item", "monster", "condition", "disease",    "status",  "action",
                                  "rule",  "race", "class",   "feat",      "background", "quickref"};
    return names[static_cast<int>(kind)];
}

std::optional<RefKind> refKindForTag(const std::string& tag) {
    static const std::map<std::string, RefKind> tags = {
        {"spell", RefKind::Spell},         {"item", RefKind::Item},        {"creature", RefKind::Monster},
        {"condition", RefKind::Condition}, {"disease", RefKind::Disease},  {"status", RefKind::Status},
        {"action", RefKind::Action},       {"variantrule", RefKind::Rule}, {"race", RefKind::Race},
        {"class", RefKind::Class},         {"feat", RefKind::Feat},        {"background", RefKind::Background},
        {"quickref", RefKind::QuickRef}}; // not a 5etools tag: the app's own quick reference links
    const auto it = tags.find(toLower(tag));
    if (it == tags.end()) return std::nullopt;
    return it->second;
}

int RefEntry::edition() const { return editionOf(editionField, source); }

const RefEntry* ReferenceData::find(RefKind kind, const std::string& name, const std::string& source,
                                    bool prefer2024) const {
    const RefEntry* best = nullptr;
    for (const auto& e : entries) {
        if (e.kind != kind || !equalsIgnoreCase(e.name, name)) continue;
        if (!source.empty() && equalsIgnoreCase(e.source, source)) return &e;
        const bool wanted = (e.edition() == 2024) == prefer2024;
        if (!best || (wanted && (best->edition() == 2024) != prefer2024)) best = &e;
    }
    return best;
}

std::vector<RefFacetDef> refFacets(RefKind kind) {
    switch (kind) {
    case RefKind::Spell:
        return {{"level", "Level", false},
                {"school", "School", false},
                {"class", "Class", true},
                {"components", "Components", true},
                {"damage", "Damage type", true},
                {"conditions", "Conditions", true},
                {"concentration", "Concentration", false},
                {"ritual", "Ritual", false}};
    case RefKind::Item:
        return {{"type", "Type", false}, {"rarity", "Rarity", false}, {"attunement", "Attunement", false}};
    case RefKind::Monster:
        return {{"cr", "CR", false},
                {"type", "Type", false},
                {"size", "Size", false},
                {"environment", "Environment", true}};
    case RefKind::Rule: return {{"type", "Type", false}};
    case RefKind::Feat:
        return {{"category", "Category", false},
                {"abilityBonus", "Ability bonus", true},
                {"prereq", "Prerequisite", true},
                {"benefits", "Benefits", true}};
    case RefKind::QuickRef: return {{"section", "Section", false}};
    default: return {};
    }
}

std::vector<std::string> refFacetValues(const RefEntry& e, const std::string& key) {
    if (key == "source") return {e.source};
    const auto it = e.filters.find(key);
    if (it == e.filters.end() || it->second.empty()) return {};
    const auto defs = refFacets(e.kind);
    const bool list =
        std::any_of(defs.begin(), defs.end(), [&key](const RefFacetDef& d) { return d.list && key == d.key; });
    if (!list) return {it->second};
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start < it->second.size()) {
        const auto comma = it->second.find(',', start);
        const std::string v =
            trim(it->second.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
        if (!v.empty()) out.push_back(v);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

RefQuery parseRefQuery(const std::string& query, RefKind kind) {
    RefQuery q;
    const auto defs = refFacets(kind);
    std::vector<std::string> words;
    std::string word;
    bool quoted = false;
    for (const char c : query) {
        if (c == '"') {
            quoted = !quoted;
        } else if (c == ' ' && !quoted) {
            if (!word.empty()) words.push_back(word);
            word.clear();
        } else {
            word += c;
        }
    }
    if (!word.empty()) words.push_back(word);
    for (const auto& w : words) {
        const auto colon = w.find(':');
        if (colon != std::string::npos && colon > 0 && colon + 1 < w.size()) {
            const std::string key = toLower(w.substr(0, colon));
            std::string found;
            if (key == "source" || key == "book") found = "source";
            for (const auto& d : defs)
                if (key == toLower(d.key) || key == toLower(d.label)) found = d.key;
            if (!found.empty()) {
                q.tags.emplace_back(found, w.substr(colon + 1));
                continue;
            }
        }
        q.text += (q.text.empty() ? "" : " ") + w;
    }
    return q;
}

std::vector<const RefEntry*> searchReferenceFacets(const ReferenceData& data, RefKind kind, const std::string& query,
                                                   int edition, const std::map<std::string, RefFacet>& facets) {
    const RefQuery q = parseRefQuery(query, kind);
    const auto defs = refFacets(kind);
    const auto hasValue = [](const std::vector<std::string>& have, const std::string& v) {
        return std::any_of(have.begin(), have.end(), [&v](const std::string& h) { return equalsIgnoreCase(h, v); });
    };
    std::vector<const RefEntry*> out;
    for (const auto& e : data.entries) {
        if (e.kind != kind) continue;
        if (edition == 2014 && e.edition() == 2024) continue;
        if (edition == 2024 && e.reprinted) continue;
        if (!q.text.empty() && !containsIgnoreCase(e.name, q.text)) {
            // D&D Beyond style: the search also finds a type, rarity, school, damage type... by its name.
            bool tagged = false;
            for (const auto& d : defs)
                if (hasValue(refFacetValues(e, d.key), q.text)) tagged = true;
            if (!tagged) continue;
        }
        bool ok = true;
        for (const auto& [key, value] : q.tags)
            if (!hasValue(refFacetValues(e, key), value)) ok = false;
        for (const auto& [key, f] : facets) {
            if (!ok) break;
            if (f.include.empty() && f.exclude.empty()) continue;
            const auto have = refFacetValues(e, key);
            for (const auto& x : f.exclude)
                if (hasValue(have, x)) ok = false;
            if (!f.include.empty()) {
                const auto n = std::count_if(f.include.begin(), f.include.end(),
                                             [&](const std::string& v) { return hasValue(have, v); });
                if (f.matchAll ? n != static_cast<long>(f.include.size()) : n == 0) ok = false;
            }
        }
        if (ok) out.push_back(&e);
    }
    return out;
}

std::vector<const RefEntry*> searchReference(const ReferenceData& data, RefKind kind, const std::string& query,
                                             int edition, const std::vector<std::string>& books,
                                             const std::map<std::string, std::string>& filters) {
    std::map<std::string, RefFacet> facets;
    if (!books.empty()) facets["source"].include = books;
    for (const auto& [key, wanted] : filters)
        if (!wanted.empty()) facets[key].include = {wanted};
    std::vector<const RefEntry*> out;
    for (const auto* e : searchReferenceFacets(data, kind, "", edition, facets))
        if (query.empty() || containsIgnoreCase(e->name, query)) out.push_back(e);
    return out;
}

std::string nodesMarkdown(const std::vector<EntryNode>& nodes, int depth) {
    std::string out;
    nodesToMarkdown(nodes, out, depth);
    while (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

std::string referenceNoteText(const RefEntry& entry) {
    Note note = Note::parse("");
    note.setList("tags", {refKindSingular(entry.kind), "dnd-toolbox/reference"});
    note.set("source", entry.source);
    note.set("edition", entry.edition());
    std::string body = "# " + entry.name + "\n\n";
    if (!entry.subtitle.empty()) body += "*" + entry.subtitle + "*\n\n";
    for (const auto& [k, v] : entry.facts) body += "**" + k + ":** " + monsterPlainText(v) + "  \n";
    if (!entry.facts.empty()) body += "\n";
    nodesToMarkdown(entry.body, body, 2);
    body += "*Source: " + entry.source + (entry.page ? " p. " + std::to_string(entry.page) : "") + "*\n";
    note.body = body;
    return note.serialize();
}

std::string suggestedCharacteristicsJson(const RefEntry& background) {
    nlohmann::json out = {{"traits", nlohmann::json::array()},
                          {"ideals", nlohmann::json::array()},
                          {"bonds", nlohmann::json::array()},
                          {"flaws", nlohmann::json::array()}};
    const auto walk = [&out](const std::vector<EntryNode>& nodes, const auto& self) -> void {
        for (const auto& node : nodes) {
            if (node.kind == EntryNode::Kind::Table && node.columns.size() >= 2) {
                const std::string column = stripTags(node.columns.back());
                const char* key = column.find("Personality") != std::string::npos ? "traits"
                                  : column.find("Ideal") != std::string::npos     ? "ideals"
                                  : column.find("Bond") != std::string::npos      ? "bonds"
                                  : column.find("Flaw") != std::string::npos      ? "flaws"
                                                                                  : nullptr;
                if (key)
                    for (const auto& row : node.rows)
                        if (!row.empty() && !row.back().empty()) out[key].push_back(stripTags(row.back()));
            }
            self(node.children, self);
        }
    };
    walk(background.body, walk);
    return out.dump();
}

} // namespace dnd
