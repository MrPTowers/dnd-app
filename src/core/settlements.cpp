#include "core/settlements.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>

namespace dnd {

namespace {
bool inTemplates(const std::string& folder) { return folder == "Templates" || folder.rfind("Templates/", 0) == 0; }

bool tagged(const VaultNote& n, const char* tag) {
    return std::any_of(n.tags.begin(), n.tags.end(), [tag](const std::string& t) { return equalsIgnoreCase(t, tag); });
}

// "[[Queendom of Adria|Adria]]" -> "Queendom of Adria"; plain text stays.
std::string linkTarget(std::string value) {
    value = trim(value);
    const auto links = parseWikiLinks(value);
    return links.empty() ? value : links.front().target;
}

} // namespace

std::string withCommas(long long n) {
    std::string digits = std::to_string(n), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

std::vector<SettlementInfo> vaultSettlements(const VaultIndex& vault) {
    std::vector<SettlementInfo> out;
    for (const auto& n : vault.notes()) {
        if (inTemplates(n.folder) || !tagged(n, "settlement")) continue;
        const auto text = vault.text(n.path);
        const Note note = Note::parse(text ? *text : "");
        out.push_back({n.path, n.title, trim(note.get("type", "")), linkTarget(note.get("nation", "")),
                       linkTarget(note.get("region", "")), parsePopulation(note.get("population", ""))});
    }
    std::sort(out.begin(), out.end(),
              [](const SettlementInfo& a, const SettlementInfo& b) { return toLower(a.title) < toLower(b.title); });
    return out;
}

const SettlementInfo* findSettlement(const std::vector<SettlementInfo>& list, const std::string& pathOrTitle) {
    for (const auto& s : list)
        if (s.path == pathOrTitle || equalsIgnoreCase(s.title, pathOrTitle)) return &s;
    return nullptr;
}

long long parsePopulation(const std::string& text) {
    long long n = -1;
    std::size_t i = 0;
    while (i < text.size() && !std::isdigit(static_cast<unsigned char>(text[i]))) ++i;
    if (i == text.size()) return -1;
    n = 0;
    double fraction = 0, scale = 0.1;
    bool afterPoint = false;
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (std::isdigit(static_cast<unsigned char>(c))) {
            if (afterPoint) {
                fraction += (c - '0') * scale;
                scale /= 10;
            } else {
                n = n * 10 + (c - '0');
            }
        } else if (c == '.' && !afterPoint && i + 1 < text.size() &&
                   std::isdigit(static_cast<unsigned char>(text[i + 1])) &&
                   text.find_first_of("kKmM", i) != std::string::npos) {
            afterPoint = true; // "2.5k"
        } else if (c == ',' || c == ' ' || c == '.' || c == '\'') {
            if (i + 1 >= text.size() || !std::isdigit(static_cast<unsigned char>(text[i + 1]))) break;
        } else {
            break;
        }
    }
    while (i < text.size() && text[i] == ' ') ++i;
    if (i < text.size()) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
        if (c == 'k') return static_cast<long long>((static_cast<double>(n) + fraction) * 1000);
        if (c == 'm') return static_cast<long long>((static_cast<double>(n) + fraction) * 1000000);
    }
    return n;
}

Settlement settlementSize(const SettlementInfo& s) {
    const std::string type = toLower(s.type);
    const auto has = [&type](const char* word) { return type.find(word) != std::string::npos; };
    if (has("metropolis") || has("capital")) return Settlement::Metropolis;
    if (has("city")) return Settlement::City;
    if (has("town")) return Settlement::Town;
    if (has("village") || has("hamlet") || has("thorp") || has("outpost") || has("camp")) return Settlement::Village;
    if (s.population >= 0) {
        if (s.population < 1000) return Settlement::Village;
        if (s.population < 6000) return Settlement::Town;
        if (s.population < 25000) return Settlement::City;
        return Settlement::Metropolis;
    }
    return Settlement::Town;
}

std::string settlementSummary(const SettlementInfo& s) {
    std::string out;
    const auto add = [&out](const std::string& part) {
        if (!part.empty()) out += (out.empty() ? "" : " \xC2\xB7 ") + part;
    };
    if (!s.type.empty()) {
        std::string type = s.type;
        type[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(type[0])));
        add(type);
    }
    if (s.population >= 0) add("pop. " + withCommas(s.population));
    add(s.nation);
    if (s.nation.empty()) add(s.region);
    return out;
}

std::vector<const VaultNote*> settlementPeople(const VaultIndex& vault, const std::string& settlementPath) {
    std::vector<const VaultNote*> out;
    for (const auto& n : vault.notes()) {
        if (inTemplates(n.folder) || !tagged(n, "npc")) continue;
        const auto text = vault.text(n.path);
        if (!text) continue;
        for (const auto& value : Note::parse(*text).getList("location")) {
            const std::string target = linkTarget(value);
            if (target.empty()) continue;
            const VaultNote* where = vault.resolve(target, n.path);
            if (where && where->path == settlementPath) {
                out.push_back(&n);
                break;
            }
        }
    }
    std::sort(out.begin(), out.end(),
              [](const VaultNote* a, const VaultNote* b) { return toLower(a->title) < toLower(b->title); });
    return out;
}

} // namespace dnd
