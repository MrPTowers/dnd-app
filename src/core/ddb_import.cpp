#include "core/ddb_import.h"
#include "core/json_util.h"

#include "core/campaign.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <tuple>

namespace dnd {

using nlohmann::json;

namespace {

// D&D Beyond can list the same spell twice for one source (an Air Genasi's Feather Fall and
// Levitate): keep one.
void addSpellOnce(Character& c, const CharacterSpell& spell) {
    for (auto& s : c.spells)
        if (s.level == spell.level && s.source == spell.source && equalsIgnoreCase(s.name, spell.name)) {
            // D&D Beyond lists a species spell twice, once with its uses: keep them (#492).
            if (s.uses == 0 && spell.uses > 0) {
                s.uses = spell.uses;
                s.used = spell.used;
                s.shortRest = spell.shortRest;
            }
            return;
        }
    c.spells.push_back(spell);
}

const char* const kAbilityNames[6] = {"strength", "dexterity", "constitution", "intelligence", "wisdom", "charisma"};

const json& field(const json& j, const char* key) {
    static const json null;
    return j.is_object() && j.contains(key) ? j[key] : null;
}
std::string signedText(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

// A feature's text says its damage adds an ability modifier: "1d6 plus the ability modifier you used for the
// attack roll", "your Martial Arts die + your Wisdom modifier" (#366).
bool damageAddsModifier(const std::string& text) {
    static const std::regex says(
        R"((\dd\d+|die)\s+(plus|\+)\s+(the ability modifier you used|your (strength|dexterity|constitution|intelligence|wisdom|charisma|spellcasting ability) modifier))",
        std::regex::icase);
    return std::regex_search(text, says);
}
// The numbers D&D Beyond fills into an action's short text (#492).
struct SnippetValues {
    std::array<int, 6> mods{};
    int prof = 0, classLevel = 0, characterLevel = 0, limitedUse = 0;
    std::string scale; // {{scalevalue}}: the feature's dice at this level ("1d6")
};

// "{{savedc:wis}}", "{{classlevel*5#unsigned}}", "{{(modifier:dex+classlevel)#signed}}", "{{scalevalue}}": each
// filled in; one it can't work out is dropped.
std::string fillSnippet(const std::string& text, const SnippetValues& v) {
    static const char* const keys[6] = {"str", "dex", "con", "int", "wis", "cha"};
    const auto abilityOf = [&](const std::string& k) -> std::optional<int> {
        for (int i = 0; i < 6; ++i)
            if (k == keys[i]) return v.mods[static_cast<std::size_t>(i)];
        return std::nullopt;
    };
    const auto term = [&](std::string t) -> std::optional<int> {
        t = trim(t);
        if (t.empty()) return std::nullopt;
        if (std::all_of(t.begin(), t.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)); }))
            return std::stoi(t.substr(0, 6));
        if (t == "proficiency") return v.prof;
        if (t == "classlevel") return v.classLevel;
        if (t == "characterlevel") return v.characterLevel;
        if (t == "limiteduse") return v.limitedUse;
        if (t.rfind("modifier:", 0) == 0) return abilityOf(t.substr(9));
        if (t.rfind("savedc:", 0) == 0)
            if (const auto m = abilityOf(t.substr(7))) return 8 + v.prof + *m;
        if (t.rfind("spellattack:", 0) == 0)
            if (const auto m = abilityOf(t.substr(12))) return v.prof + *m;
        return std::nullopt;
    };
    std::string out;
    std::size_t pos = 0;
    while (true) {
        const auto open = text.find("{{", pos);
        if (open == std::string::npos) break;
        const auto close = text.find("}}", open);
        if (close == std::string::npos) break;
        out += text.substr(pos, open - pos);
        std::string expr = toLower(text.substr(open + 2, close - open - 2)), format;
        if (const auto hash = expr.find('#'); hash != std::string::npos) {
            format = expr.substr(hash + 1);
            expr = expr.substr(0, hash);
        }
        expr.erase(
            std::remove_if(expr.begin(), expr.end(), [](char ch) { return ch == '(' || ch == ')' || ch == ' '; }),
            expr.end());
        if (expr == "scalevalue") {
            out += v.scale;
        } else {
            // Terms joined by + and -, each maybe times or over a number ("classlevel*5").
            std::optional<int> total = 0;
            std::size_t i = 0;
            int sign = 1;
            while (total && i <= expr.size()) {
                const auto next = expr.find_first_of("+-", i);
                std::string part = expr.substr(i, next == std::string::npos ? std::string::npos : next - i);
                int factor = 1, divisor = 1;
                if (const auto star = part.find('*'); star != std::string::npos) {
                    factor = term(part.substr(star + 1)).value_or(1);
                    part = part.substr(0, star);
                } else if (const auto slash = part.find('/'); slash != std::string::npos) {
                    divisor = std::max(1, term(part.substr(slash + 1)).value_or(1));
                    part = part.substr(0, slash);
                }
                const auto value = term(part);
                if (!value)
                    total.reset();
                else
                    *total += sign * (*value * factor / divisor);
                if (next == std::string::npos) break;
                sign = expr[next] == '-' ? -1 : 1;
                i = next + 1;
            }
            if (total) {
                if (format == "signed")
                    out += signedText(*total);
                else if (format == "unsigned")
                    out += std::to_string(std::abs(*total));
                else
                    out += std::to_string(*total);
            }
        }
        pos = close + 2;
    }
    return out + text.substr(pos);
}

int abilityMod(int score) { return score >= 10 ? (score - 10) / 2 : -((11 - score) / 2); }

// "Light Armor" style names for DDB slugs without a friendly name.
std::string titleCase(std::string slug) {
    bool start = true;
    for (auto& c : slug) {
        if (c == '-') c = ' ';
        c = static_cast<char>(start ? std::toupper(static_cast<unsigned char>(c)) : c);
        start = c == ' ';
    }
    return slug;
}

struct Modifier {
    std::string type, subType, name;
    int value = 0;
    int componentId = 0;
    std::string group;       // race, class, background, item, feat, condition
    std::string restriction; // "against effects you can see"
};

} // namespace

std::optional<std::string> ddbCharacterId(const std::string& linkOrId) {
    std::string s = linkOrId;
    const auto at = s.find("characters/");
    if (at != std::string::npos) s = s.substr(at + 11);
    s.erase(0, s.find_first_not_of(" \t"));
    std::string id;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) break;
        id.push_back(c);
    }
    if (id.size() < 3) return std::nullopt;
    return id;
}

std::string ddbCharacterApiUrl(const std::string& id) {
    return "https://character-service.dndbeyond.com/character/v5/character/" + id;
}

namespace {

// A <table>...</table> (the inner HTML) as a markdown table: one row per <tr>, cells from <td>/<th>
// as one line each, a separator after the first row. A <caption> becomes a bold line above it.
std::string htmlTableToMarkdown(const std::string& inner) {
    const std::string low = toLower(inner);
    std::vector<std::vector<std::string>> rows;
    std::string caption;
    if (const auto c = low.find("<caption"); c != std::string::npos) {
        const auto open = low.find('>', c), close = low.find("</caption>", c);
        if (open != std::string::npos && close != std::string::npos && open < close)
            caption = ddbHtmlToText(inner.substr(open + 1, close - open - 1));
    }
    std::size_t at = 0;
    while ((at = low.find("<tr", at)) != std::string::npos) {
        const auto rowEnd = std::min(low.find("</tr>", at), low.size());
        std::vector<std::string> cells;
        std::size_t c = at;
        while (true) {
            const auto td = low.find("<td", c), th = low.find("<th", c);
            const auto cell = std::min(td, th);
            if (cell == std::string::npos || cell >= rowEnd) break;
            const auto open = low.find('>', cell);
            if (open == std::string::npos) break;
            auto close = std::min(low.find("</td>", open), low.find("</th>", open));
            close = std::min(close, rowEnd);
            std::string text = ddbHtmlToText(inner.substr(open + 1, close - open - 1));
            std::replace(text.begin(), text.end(), '\n', ' ');
            std::string escaped;
            for (char ch : text) escaped += ch == '|' ? std::string("\\|") : std::string(1, ch);
            cells.push_back(escaped);
            c = close + 1;
        }
        if (!cells.empty()) rows.push_back(std::move(cells));
        at = rowEnd + 1;
    }
    if (rows.empty()) return "";
    std::size_t columns = 0;
    for (const auto& r : rows) columns = std::max(columns, r.size());
    std::string out = caption.empty() ? "\n" : "\n**" + caption + "**\n\n";
    for (std::size_t r = 0; r < rows.size(); ++r) {
        out += "|";
        for (std::size_t k = 0; k < columns; ++k)
            out.append(" ").append(k < rows[r].size() ? rows[r][k] : "").append(" |");
        out += "\n";
        if (r == 0) {
            out += "|";
            for (std::size_t k = 0; k < columns; ++k) out += " --- |";
            out += "\n";
        }
    }
    return out + "\n";
}

} // namespace

std::string ddbHtmlToText(const std::string& html) {
    std::string out;
    std::size_t i = 0;
    while (i < html.size()) {
        const char c = html[i];
        if (c == '<') {
            const auto end = html.find('>', i);
            if (end == std::string::npos) break;
            std::string tag = toLower(html.substr(i + 1, end - i - 1));
            const bool closing = !tag.empty() && tag[0] == '/';
            if (closing) tag.erase(0, 1);
            tag = tag.substr(0, tag.find_first_of(" /"));
            if (tag == "table" && !closing) { // the whole table at once, as markdown
                const auto close = toLower(html).find("</table>", end);
                const std::size_t stop = close == std::string::npos ? html.size() : close;
                out += htmlTableToMarkdown(html.substr(end + 1, stop - end - 1));
                i = close == std::string::npos ? html.size() : close + 8;
                continue;
            }
            if (tag == "li" && !closing)
                out += "\n- ";
            else if (((tag == "p" || tag == "ul" || tag == "ol" || tag == "table" || tag == "tr" || tag == "h4" ||
                       tag == "h5" || tag == "h3") &&
                      closing) ||
                     tag == "br")
                out += "\n";
            else if ((tag == "td" || tag == "th") && closing)
                out += " | ";
            else if (tag == "strong" || tag == "b")
                out += "**";
            else if (tag == "em" || tag == "i")
                out += "*";
            i = end + 1;
            continue;
        }
        if (c == '&') {
            const auto end = html.find(';', i);
            if (end != std::string::npos && end - i <= 8) {
                static const std::map<std::string, std::string> entities = {{"amp", "&"},
                                                                            {"lt", "<"},
                                                                            {"gt", ">"},
                                                                            {"quot", "\""},
                                                                            {"apos", "'"},
                                                                            {"nbsp", " "},
                                                                            {"rsquo", "\xe2\x80\x99"},
                                                                            {"lsquo", "\xe2\x80\x98"},
                                                                            {"rdquo", "\xe2\x80\x9d"},
                                                                            {"ldquo", "\xe2\x80\x9c"},
                                                                            {"mdash", "\xe2\x80\x94"},
                                                                            {"ndash", "\xe2\x80\x93"},
                                                                            {"hellip", "..."},
                                                                            {"times", "\xc3\x97"}};
                const auto it = entities.find(html.substr(i + 1, end - i - 1));
                if (it != entities.end()) {
                    out += it->second;
                    i = end + 1;
                    continue;
                }
            }
        }
        if (c != '\r') out.push_back(c);
        ++i;
    }
    // Tidy blank lines and trailing spaces.
    std::string tidy;
    int newlines = 0;
    for (char c : out) {
        if (c == '\n') {
            while (!tidy.empty() && tidy.back() == ' ') tidy.pop_back();
            if (++newlines <= 2) tidy.push_back(c);
        } else {
            if (newlines > 0 && c == ' ') continue;
            newlines = 0;
            tidy.push_back(c);
        }
    }
    const auto b = tidy.find_first_not_of("\n ");
    const auto e = tidy.find_last_not_of("\n ");
    return b == std::string::npos ? "" : tidy.substr(b, e - b + 1);
}

namespace {

// A homebrew spell's details from D&D Beyond (5etools has no entry for it) as markdown; "" for any other spell.
std::string homebrewSpellText(const json& def) {
    if (!jsonFlag(def, "isHomebrew")) return "";
    const int level = jsonInt(def, "level");
    const std::string school = toLower(jsonString(def, "school"));
    std::string md = "*" +
                     (level == 0 ? titleCase(school) + " cantrip" : "Level " + std::to_string(level) + " " + school) +
                     (jsonFlag(def, "ritual") ? " (ritual)" : "") + "*\n\n";
    const json& act = field(def, "activation");
    const int t = std::max(1, jsonInt(act, "activationTime", 1));
    const auto plural = [t](const char* one, const char* many) {
        return std::to_string(t) + " " + (t == 1 ? one : many);
    };
    std::string casting = jsonString(def, "castingTimeDescription");
    switch (jsonInt(act, "activationType")) {
    case 1: casting = plural("action", "actions") + (casting.empty() ? "" : ", " + casting); break;
    case 3: casting = "1 bonus action" + (casting.empty() ? "" : ", " + casting); break;
    case 4: casting = "1 reaction" + (casting.empty() ? "" : ", " + casting); break;
    case 6: casting = plural("minute", "minutes"); break;
    case 7: casting = plural("hour", "hours"); break;
    default: break;
    }
    const json& range = field(def, "range");
    const std::string origin = jsonString(range, "origin");
    std::string reach = origin == "Ranged" ? std::to_string(jsonInt(range, "rangeValue")) + " feet" : origin;
    if (jsonInt(range, "aoeValue") > 0)
        reach +=
            " (" + std::to_string(jsonInt(range, "aoeValue")) + "-foot " + toLower(jsonString(range, "aoeType")) + ")";
    std::string parts;
    for (const json& p : field(def, "components"))
        if (p.is_number_integer() && p.get<int>() >= 1 && p.get<int>() <= 3)
            parts += std::string(parts.empty() ? "" : ", ") + "VSM"[p.get<int>() - 1];
    if (!jsonString(def, "componentsDescription").empty())
        parts += " (" + jsonString(def, "componentsDescription") + ")";
    const json& dur = field(def, "duration");
    const std::string kind = jsonString(dur, "durationType");
    const int n = jsonInt(dur, "durationInterval");
    const std::string span =
        n > 0 ? std::to_string(n) + " " + toLower(jsonString(dur, "durationUnit")) + (n == 1 ? "" : "s") : "";
    const std::string lasts = kind == "Concentration" ? "Concentration, up to " + span : kind == "Time" ? span : kind;
    const auto line = [&md](const char* label, const std::string& v) {
        if (!v.empty()) md += std::string("**") + label + ":** " + v + "\n";
    };
    line("Casting Time", casting);
    line("Range", reach);
    line("Components", parts);
    line("Duration", lasts);
    return md + "\n" + ddbHtmlToText(jsonString(def, "description"));
}

} // namespace

std::optional<Character> characterFromDdb(const std::string& text, std::string* error) {
    const json root = json::parse(text, nullptr, false);
    const json& d = root.is_object() && root.contains("data") ? root["data"] : root;
    if (!d.is_object() || !d.contains("stats") || !d.contains("classes") || !d.contains("name")) {
        if (error)
            *error = root.is_object() && root.contains("message") && root["message"].is_string()
                         ? root["message"].get<std::string>()
                         : "this isn't a D&D Beyond character";
        return std::nullopt;
    }

    Character c;
    c.name = jsonString(d, "name");
    c.player = jsonString(d, "username");
    if (d.contains("id") && d["id"].is_number_integer()) c.ddbId = std::to_string(d["id"].get<long long>());
    c.species = jsonString(field(d, "race"), "fullName");
    c.background = jsonString(field(field(d, "background"), "definition"), "name");
    // A custom background ("Tempestarii"): its own name, its feature from the background it borrows.
    const json& customBg = field(field(d, "background"), "customBackground");
    if (jsonFlag(field(d, "background"), "hasCustomBackground") && !jsonString(customBg, "name").empty())
        c.background = jsonString(customBg, "name");
    // The species', class' and subclass' own write-ups, for the details panel from the header.
    if (const std::string text = ddbHtmlToText(jsonString(field(d, "race"), "description")); !text.empty())
        c.descriptions.emplace_back(c.species, text);
    for (const json& k : field(d, "classes")) {
        for (const json* def : {&field(k, "definition"), &field(k, "subclassDefinition")})
            if (const std::string text = ddbHtmlToText(jsonString(*def, "description"));
                !text.empty() && !jsonString(*def, "name").empty())
                c.descriptions.emplace_back(jsonString(*def, "name"), text);
    }
    // D&D Beyond's settings: hit points per level, encumbrance, coin weight.
    const json& prefs = field(d, "preferences");
    if (const int hp = jsonInt(prefs, "hitPointType"); hp == 1 || hp == 2)
        c.settings.hpType = hp == 1 ? "fixed" : "rolled";
    if (const int enc = jsonInt(prefs, "encumbranceType"); enc >= 1 && enc <= 3)
        c.settings.encumbrance = enc == 1 ? "on" : enc == 2 ? "off" : "variant";
    if (prefs.contains("ignoreCoinWeight") && prefs["ignoreCoinWeight"].is_boolean())
        c.settings.coinWeight = !prefs["ignoreCoinWeight"].get<bool>();
    static const char* const lifestyles[] = {"",       "Wretched",    "Squalid", "Poor",
                                             "Modest", "Comfortable", "Wealthy", "Aristocratic"};
    if (const int life = jsonInt(d, "lifestyleId"); life > 0 && life < 8) c.details.lifestyle = lifestyles[life];
    static const char* const alignments[] = {
        "",        "Lawful Good",     "Neutral Good", "Chaotic Good", "Lawful Neutral",
        "Neutral", "Chaotic Neutral", "Lawful Evil",  "Neutral Evil", "Chaotic Evil"};
    const int alignment = jsonInt(d, "alignmentId");
    if (alignment > 0 && alignment < 10) c.alignment = alignments[alignment];
    c.experience = jsonInt(d, "currentXp");
    c.portrait = jsonString(field(d, "decorations"), "avatarUrl");

    // Classes (the starting class first, as DDB lists it).
    std::map<long long, std::string> classById;
    std::set<int> startingClassFeatures, otherClassFeatures;
    int spellAbility = -1;
    c.edition = 2014;
    for (const json& k : field(d, "classes")) {
        const json& def = field(k, "definition");
        CharacterClass cc;
        cc.name = jsonString(def, "name");
        cc.subclass = jsonString(field(k, "subclassDefinition"), "name");
        cc.level = std::clamp(jsonInt(k, "level", 1), 1, 20);
        cc.hitDie = jsonInt(def, "hitDice", 8);
        cc.hitDiceUsed = std::clamp(jsonInt(k, "hitDiceUsed"), 0, cc.level);
        if (field(k, "id").is_number_integer()) classById[k["id"].get<long long>()] = cc.name;
        for (const json& f : field(k, "classFeatures"))
            (jsonFlag(k, "isStartingClass") ? startingClassFeatures : otherClassFeatures)
                .insert(jsonInt(field(f, "definition"), "id"));
        for (const json& s : field(def, "sources"))
            if (jsonInt(s, "sourceId") == 145 || jsonInt(s, "sourceId") == 148)
                c.edition = 2024; // 2024 PHB / free rules
        if (spellAbility < 0 && jsonFlag(def, "canCastSpells") && jsonInt(def, "spellCastingAbilityId") > 0)
            spellAbility = jsonInt(def, "spellCastingAbilityId") - 1;
        // A subclass that casts (Eldritch Knight, Way of the Four Elements: Remastered) (#492).
        if (const json& sub = field(k, "subclassDefinition");
            spellAbility < 0 && jsonInt(sub, "spellCastingAbilityId") > 0)
            spellAbility = jsonInt(sub, "spellCastingAbilityId") - 1;
        if (jsonFlag(k, "isStartingClass"))
            c.classes.insert(c.classes.begin(), cc);
        else
            c.classes.push_back(cc);
    }
    if (spellAbility >= 0 && spellAbility < 6)
        c.spellcastingAbility = kAbilityKeys[static_cast<std::size_t>(spellAbility)];

    // Items, so item modifiers only count while equipped (and attuned when they need it).
    std::set<int> activeItems;
    for (const json& i : field(d, "inventory")) {
        const json& def = field(i, "definition");
        if (jsonFlag(i, "equipped") && (!jsonFlag(def, "canAttune") || jsonFlag(i, "isAttuned")))
            activeItems.insert(jsonInt(def, "id"));
    }

    // Modifiers that apply.
    std::vector<Modifier> mods;
    for (const auto& [group, list] : field(d, "modifiers").items()) {
        if (!list.is_array()) continue;
        for (const json& m : list) {
            Modifier mod{jsonString(m, "type"),
                         jsonString(m, "subType"),
                         jsonString(m, "friendlySubtypeName"),
                         jsonInt(m, "fixedValue", jsonInt(m, "value")),
                         jsonInt(m, "componentId"),
                         group,
                         ""};
            mod.restriction = jsonString(m, "restriction");
            if (group == "item" && !activeItems.count(mod.componentId)) continue;
            // A class taken later in a multiclass grants only some of its proficiencies.
            if (group == "class" && m.contains("availableToMulticlass") && m["availableToMulticlass"].is_boolean() &&
                !m["availableToMulticlass"].get<bool>() && otherClassFeatures.count(mod.componentId) &&
                !startingClassFeatures.count(mod.componentId))
                continue;
            mods.push_back(mod);
        }
    }
    const auto sumBonus = [&mods](const std::string& subType) {
        int total = 0;
        for (const auto& m : mods)
            if (m.type == "bonus" && m.subType == subType) total += m.value;
        return total;
    };

    // Ability scores: base + bonuses, or the override.
    for (std::size_t i = 0; i < 6; ++i) {
        int base = 10, bonus = 0;
        std::optional<int> override;
        for (const json& s : field(d, "stats"))
            if (jsonInt(s, "id") == static_cast<int>(i) + 1) base = jsonInt(s, "value", 10);
        for (const json& s : field(d, "bonusStats"))
            if (jsonInt(s, "id") == static_cast<int>(i) + 1) bonus = jsonInt(s, "value", 0);
        for (const json& s : field(d, "overrideStats"))
            if (jsonInt(s, "id") == static_cast<int>(i) + 1 && s["value"].is_number()) override = jsonInt(s, "value");
        int score = base + bonus + sumBonus(std::string(kAbilityNames[i]) + "-score");
        for (const auto& m : mods)
            if (m.type == "set" && m.subType == std::string(kAbilityNames[i]) + "-score")
                score = std::max(score, m.value);
        c.abilities[i] = override ? *override : score;
    }

    // Proficiencies.
    std::set<std::string> skillSlugs;
    for (const auto& s : characterSkills()) {
        std::string slug = toLower(s.name);
        std::replace(slug.begin(), slug.end(), ' ', '-');
        skillSlugs.insert(slug);
    }
    const auto skillName = [](const std::string& slug) {
        for (const auto& s : characterSkills()) {
            std::string n = toLower(s.name);
            std::replace(n.begin(), n.end(), ' ', '-');
            if (n == slug) return std::string(s.name);
        }
        return std::string();
    };
    const auto addUnique = [](std::vector<std::string>& list, const std::string& value) {
        if (!value.empty() && std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
    };
    const auto halfSkill = [&c](const std::string& name, int kind) {
        for (auto& [n, k] : c.halfSkills)
            if (n == name) {
                k = std::max(k, kind);
                return;
            }
        c.halfSkills.emplace_back(name, kind);
    };
    const auto setSkill = [&c](const std::string& name, int level) {
        for (auto& [n, l] : c.skills)
            if (n == name) {
                l = std::max(l, level);
                return;
            }
        c.skills.emplace_back(name, level);
    };
    // Musical instruments are tools (D&D Beyond names each one; 2014 and 2024 books and the Forgotten Realms').
    static const std::set<std::string> kInstruments = {
        "bagpipes", "drum",    "dulcimer", "flute",     "lute",    "lyre",      "horn",     "pan-flute",
        "shawm",    "viol",    "harp",     "birdpipes", "glaur",   "hand-drum", "longhorn", "songhorn",
        "tantan",   "thelarr", "tocken",   "wargong",   "yarting", "zulkoon"};
    for (const auto& m : mods) {
        const std::string name = m.name.empty() ? titleCase(m.subType) : m.name;
        if (m.type == "proficiency" || m.type == "expertise") {
            if (m.subType.rfind("choose-", 0) == 0) continue; // an unmade choice
            if (m.subType.size() > 14 && m.subType.compare(m.subType.size() - 14, 14, "-saving-throws") == 0) {
                for (std::size_t i = 0; i < 6; ++i)
                    if (m.subType == std::string(kAbilityNames[i]) + "-saving-throws") c.saveProficient[i] = true;
            } else if (skillSlugs.count(m.subType)) {
                setSkill(skillName(m.subType), m.type == "expertise" ? 2 : 1);
            } else if (m.type == "proficiency") {
                const std::string s = m.subType;
                if (s == "light-armor" || s == "medium-armor" || s == "heavy-armor" || s == "shields")
                    addUnique(c.armorProficiencies, name);
                else if (s.find("tools") != std::string::npos || s.find("kit") != std::string::npos ||
                         s.find("supplies") != std::string::npos || s.find("utensils") != std::string::npos ||
                         s.find("set") != std::string::npos || s.find("instrument") != std::string::npos ||
                         kInstruments.count(s) || s.find("vehicles") != std::string::npos)
                    addUnique(c.toolProficiencies, name);
                else
                    addUnique(c.weaponProficiencies, name);
            }
        } else if (m.type == "half-proficiency" && m.subType == "ability-checks") {
            c.jackOfAllTrades = true;
        } else if (m.type == "half-proficiency" || m.type == "half-proficiency-round-up") {
            // On a skill ("stealth"), an ability's checks ("dexterity-ability-checks") or all checks (rounded up).
            const int kind = m.type == "half-proficiency" ? 1 : 2;
            for (const auto& s : characterSkills()) {
                std::string slug = toLower(s.name);
                std::replace(slug.begin(), slug.end(), ' ', '-');
                if (m.subType == slug || m.subType == "ability-checks" ||
                    m.subType == std::string(kAbilityNames[static_cast<std::size_t>(s.ability)]) + "-ability-checks")
                    halfSkill(s.name, kind);
            }
        } else if ((m.type == "advantage" || m.type == "disadvantage") && m.subType.size() >= 13 &&
                   m.subType.compare(m.subType.size() - 13, 13, "saving-throws") == 0) {
            // "dexterity-saving-throws" + "against effects you can see" -> a saving throw note.
            std::string which =
                m.subType == "saving-throws" ? "" : titleCase(m.subType.substr(0, m.subType.size() - 14)) + " ";
            std::string note = std::string(m.type == "advantage" ? "Advantage" : "Disadvantage") + " on " + which +
                               "saving throws" + (m.restriction.empty() ? "" : " " + trim(m.restriction));
            addUnique(c.saveNotes, note);
        } else if (m.type == "resistance" || m.type == "immunity" || m.type == "vulnerability") {
            addUnique(m.type == "resistance" ? c.resistances
                      : m.type == "immunity" ? c.immunities
                                             : c.vulnerabilities,
                      name);
        } else if (m.type == "language") {
            addUnique(c.languages, name);
        } else if ((m.type == "sense" ||
                    (m.type == "set-base" && (m.subType == "darkvision" || m.subType == "blindsight" ||
                                              m.subType == "tremorsense" || m.subType == "truesight"))) &&
                   m.value > 0) {
            std::string sense = name + " " + std::to_string(m.value) + " ft.";
            bool replaced = false;
            for (auto& existing : c.senses)
                if (existing.rfind(name + " ", 0) == 0) {
                    if (std::stoi(existing.substr(name.size() + 1)) < m.value) existing = sense;
                    replaced = true;
                }
            if (!replaced) c.senses.push_back(sense);
        }
    }
    for (const json& p : field(d, "customProficiencies")) {
        const std::string name = jsonString(p, "name");
        const int type = jsonInt(p, "type"); // 1 skill, 2 tool, 3 language, 4 armor, 5 weapon
        if (type == 3)
            addUnique(c.languages, name);
        else if (type == 4)
            addUnique(c.armorProficiencies, name);
        else if (type == 5)
            addUnique(c.weaponProficiencies, name);
        else if (type == 2)
            addUnique(c.toolProficiencies, name);
        else if (type == 1 && !skillName(toLower(name)).empty())
            setSkill(skillName(toLower(name)), 1);
    }
    // Proficiency levels set by hand in D&D Beyond (a skill's Customize): 1 none, 2 half, 3 proficient, 4 expertise.
    static const std::map<std::string, std::string> ddbSkillIds = {
        {"2", "Athletics"},    {"3", "Acrobatics"},       {"4", "Sleight of Hand"}, {"5", "Stealth"},
        {"6", "Arcana"},       {"7", "History"},          {"8", "Investigation"},   {"9", "Nature"},
        {"10", "Religion"},    {"11", "Animal Handling"}, {"12", "Insight"},        {"13", "Medicine"},
        {"14", "Perception"},  {"15", "Survival"},        {"16", "Deception"},      {"17", "Intimidation"},
        {"18", "Performance"}, {"19", "Persuasion"}};
    for (const json& v : field(d, "characterValues")) {
        if (jsonInt(v, "typeId") != 26 || !v.contains("value") || !v["value"].is_number_integer()) continue;
        const auto skill = ddbSkillIds.find(jsonString(v, "valueId"));
        if (skill == ddbSkillIds.end()) continue;
        const int level = v["value"].get<int>();
        const std::string& name = skill->second;
        c.skills.erase(
            std::remove_if(c.skills.begin(), c.skills.end(), [&](const auto& sk) { return sk.first == name; }),
            c.skills.end());
        c.halfSkills.erase(
            std::remove_if(c.halfSkills.begin(), c.halfSkills.end(), [&](const auto& sk) { return sk.first == name; }),
            c.halfSkills.end());
        if (level == 2) c.halfSkills.emplace_back(name, 1);
        if (level >= 3) c.skills.emplace_back(name, level - 2);
    }
    for (const json& s : field(d, "customSenses"))
        if (jsonInt(s, "distance") > 0)
            c.senses.push_back(jsonString(s, "name") + " " + std::to_string(jsonInt(s, "distance")) + " ft.");

    const int level = c.level();
    const int prof = c.proficiencyBonus();
    const auto mod = [&c](std::size_t i) { return abilityMod(c.abilities[i]); };

    // Hit points.
    if (field(d, "overrideHitPoints").is_number()) {
        c.maxHp = jsonInt(d, "overrideHitPoints");
    } else {
        c.maxHp = jsonInt(d, "baseHitPoints", 1) + jsonInt(d, "bonusHitPoints") + mod(Con) * level +
                  sumBonus("hit-points-per-level") * level + sumBonus("hit-points");
    }
    c.maxHp = std::max(1, c.maxHp);
    c.hp = std::clamp(c.maxHp - jsonInt(d, "removedHitPoints"), 0, c.maxHp);
    c.tempHp = std::max(0, jsonInt(d, "temporaryHitPoints"));

    // Armor class from what's worn.
    int armorBase = 0, shield = 0;
    int armorType = 0; // 1 light, 2 medium, 3 heavy
    for (const json& i : field(d, "inventory")) {
        const json& def = field(i, "definition");
        if (!jsonFlag(i, "equipped") || !def.contains("armorClass") || !def["armorClass"].is_number()) continue;
        const int type = jsonInt(def, "armorTypeId");
        if (type == 4)
            shield = std::max(shield, jsonInt(def, "armorClass"));
        else if (type >= 1 && type <= 3 && jsonInt(def, "armorClass") > armorBase) {
            armorBase = jsonInt(def, "armorClass");
            armorType = type;
        }
    }
    int ac = armorType == 0   ? 10 + mod(Dex)
             : armorType == 1 ? armorBase + mod(Dex)
             : armorType == 2 ? armorBase + std::min(2, mod(Dex))
                              : armorBase;
    if (armorType == 0) {
        // Unarmored Defense and similar: "set" unarmored-armor-class adds an ability.
        for (const auto& m : mods)
            if (m.type == "set" && m.subType == "unarmored-armor-class") ac = std::max(ac, 10 + mod(Dex) + m.value);
        ac += sumBonus("unarmored-armor-class");
    } else {
        ac += sumBonus("armored-armor-class");
    }
    c.armorClass = ac + shield + sumBonus("armor-class");

    // Speed, initiative, passive Perception.
    c.speed = jsonInt(field(field(field(d, "race"), "weightSpeeds"), "normal"), "walk", 30) + sumBonus("speed") +
              sumBonus("speed-walking");
    // D&D Beyond's bonuses include feats (Alert, Observant): from the plain values, not ours with feats (#372).
    if (const int bonus = sumBonus("initiative"); bonus != 0)
        c.initiativeOverride = c.modifier(Dex) + (c.jackOfAllTrades ? prof / 2 : 0) + bonus;
    if (const int bonus = sumBonus("passive-perception"); bonus != 0)
        c.passivePerceptionOverride = 10 + c.skillBonus("Perception") + bonus;

    // Live state.
    c.deathSaveSuccesses = jsonInt(field(d, "deathSaves"), "successCount");
    c.deathSaveFailures = jsonInt(field(d, "deathSaves"), "failCount");
    c.inspiration = jsonFlag(d, "inspiration");
    static const char* const conditions[] = {
        "",          "Blinded",   "Charmed",   "Deafened", "Exhaustion", "Frightened", "Grappled", "Incapacitated",
        "Invisible", "Paralyzed", "Petrified", "Poisoned", "Prone",      "Restrained", "Stunned",  "Unconscious"};
    for (const json& cond : field(d, "conditions")) {
        const int id = jsonInt(cond, "id");
        if (id <= 0 || id > 15) continue;
        std::string name = conditions[id];
        if (id == 4 && jsonInt(cond, "level") > 0) name += " " + std::to_string(jsonInt(cond, "level"));
        c.conditions.push_back(name);
    }

    // Spell slots: DDB stores only what's used, so the slots come from the class levels.
    {
        int casterLevel = 0, casterClasses = 0;
        std::string singleClass;
        for (const auto& k : c.classes) {
            const std::string n = toLower(k.name), sub = toLower(k.subclass);
            int add = 0;
            if (n == "bard" || n == "cleric" || n == "druid" || n == "sorcerer" || n == "wizard")
                add = k.level;
            else if (n == "artificer")
                add = (k.level + 1) / 2;
            else if (n == "paladin" || n == "ranger")
                add = c.edition == 2024 ? (k.level + 1) / 2 : k.level / 2;
            else if (sub == "eldritch knight" || sub == "arcane trickster")
                add = k.level / 3;
            if (add > 0 || n == "artificer") {
                ++casterClasses;
                singleClass = k.name + (k.subclass.empty() ? "" : " " + k.subclass);
            }
            casterLevel += add;
            if (n == "warlock") {
                const StandardSlots pact = standardSlots("warlock", k.level, c.edition);
                c.pactSlots = pact.pactSlots;
                c.pactLevel = pact.pactLevel;
            }
        }
        if (casterClasses == 1) {
            int classLevel = 0;
            for (const auto& k : c.classes)
                if (singleClass.rfind(k.name, 0) == 0) classLevel = k.level;
            c.slotsMax = standardSlots(singleClass, classLevel, c.edition).slots;
        } else if (casterLevel > 0) {
            c.slotsMax = standardSlots("wizard", std::min(casterLevel, 20), c.edition).slots;
        }
        for (const json& s : field(d, "spellSlots")) {
            const int lvl = jsonInt(s, "level");
            if (lvl >= 1 && lvl <= 9) {
                const auto idx = static_cast<std::size_t>(lvl - 1);
                c.slotsMax[idx] = std::max(c.slotsMax[idx], jsonInt(s, "available"));
                c.slotsUsed[idx] = std::clamp(jsonInt(s, "used"), 0, c.slotsMax[idx]);
            }
        }
        for (const json& s : field(d, "pactMagic"))
            if (jsonInt(s, "level") == c.pactLevel) c.pactUsed = std::clamp(jsonInt(s, "used"), 0, c.pactSlots);
    }

    // Spells.
    for (const json& group : field(d, "classSpells")) {
        const long long classId =
            field(group, "characterClassId").is_number_integer() ? group["characterClassId"].get<long long>() : 0;
        const std::string source = classById.count(classId) ? classById[classId] : "";
        for (const json& s : field(group, "spells")) {
            CharacterSpell spell;
            spell.name = jsonString(field(s, "definition"), "name");
            spell.level = jsonInt(field(s, "definition"), "level");
            spell.prepared = jsonFlag(s, "prepared") || spell.level == 0;
            spell.alwaysPrepared = jsonFlag(s, "alwaysPrepared");
            spell.source = source;
            spell.text = homebrewSpellText(field(s, "definition"));
            if (!spell.name.empty()) addSpellOnce(c, spell);
        }
    }
    for (const auto& [group, list] : field(d, "spells").items()) {
        if (!list.is_array()) continue;
        for (const json& s : list) {
            CharacterSpell spell;
            spell.name = jsonString(field(s, "definition"), "name");
            spell.level = jsonInt(field(s, "definition"), "level");
            spell.prepared = true;
            spell.alwaysPrepared = true;
            spell.source = titleCase(group);
            spell.text = homebrewSpellText(field(s, "definition"));
            // Its own ability (an Air Genasi casts with the ability picked for the lineage) and uses (#492).
            if (const int ability = jsonInt(s, "spellCastingAbilityId"); ability > 0 && ability <= 6)
                spell.ability = kAbilityKeys[static_cast<std::size_t>(ability - 1)];
            if (const json& use = field(s, "limitedUse"); jsonInt(use, "maxUses") > 0) {
                spell.uses = std::min(99, jsonInt(use, "maxUses"));
                spell.used = std::clamp(jsonInt(use, "numberUsed"), 0, spell.uses);
                spell.shortRest = jsonInt(use, "resetType") == 1;
            }
            if (!spell.name.empty()) addSpellOnce(c, spell);
        }
    }

    // Items, coins and weapon attacks.
    const auto proficientWith = [&c](const json& def) {
        const int category = jsonInt(def, "categoryId"); // 1 simple, 2 martial
        for (const auto& p : c.weaponProficiencies) {
            const std::string l = toLower(p);
            if ((category == 1 && l == "simple weapons") || (category == 2 && l == "martial weapons")) return true;
            if (l == toLower(jsonString(def, "type")) || l == toLower(jsonString(def, "name"))) return true;
        }
        return false;
    };
    std::vector<std::pair<std::size_t, long long>> containerOf; // item index -> container entity id
    std::map<long long, std::string> itemIds;
    int monkLevel = 0;
    for (const auto& k : c.classes)
        if (equalsIgnoreCase(k.name, "Monk")) monkLevel = k.level;
    for (const json& i : field(d, "inventory")) {
        const json& def = field(i, "definition");
        CharacterItem item;
        item.name = jsonString(def, "name");
        item.quantity = std::max(1, jsonInt(i, "quantity", 1));
        item.weight = def.contains("weight") && def["weight"].is_number() ? def["weight"].get<double>() : 0.0;
        item.equipped = jsonFlag(i, "equipped");
        item.attuned = jsonFlag(i, "isAttuned");
        item.needsAttunement = jsonFlag(def, "canAttune");
        item.attunementNote = ddbHtmlToText(jsonString(def, "attunementDescription"));
        const std::string filter = jsonString(def, "filterType"), type = jsonString(def, "type");
        item.type = (filter == "Weapon" || filter == "Armor") && !type.empty() && toLower(type) != toLower(filter)
                        ? filter + " (" + toLower(type) + ")"
                    : !type.empty() ? type
                                    : filter;
        item.rarity = jsonString(def, "rarity");
        for (const json& p : field(def, "properties"))
            if (!jsonString(p, "name").empty())
                item.properties += (item.properties.empty() ? "" : ", ") + jsonString(p, "name");
        if (def.contains("cost") && def["cost"].is_number() && def["cost"].get<double>() > 0) {
            std::ostringstream cost;
            cost << def["cost"].get<double>() << " gp";
            item.cost = cost.str();
        }
        item.description = ddbHtmlToText(jsonString(def, "description"));
        item.homebrew = jsonFlag(def, "isHomebrew");
        for (const json& t : field(def, "tags"))
            if (t.is_string()) item.tags += (item.tags.empty() ? "" : ", ") + t.get<std::string>();
        // Charges (a Wand, a Sending Stone, a homebrew device): D&D Beyond keeps them on the inventory entry.
        if (const json& use = field(i, "limitedUse"); jsonInt(use, "maxUses") > 0) {
            item.charges = jsonInt(use, "maxUses");
            item.chargesUsed = std::clamp(jsonInt(use, "numberUsed"), 0, item.charges);
            const std::string reset = jsonString(use, "resetType");
            item.chargesReset = reset == "ShortRest"  ? "short"
                                : reset == "LongRest" ? "long"
                                : reset == "Dawn"     ? "dawn"
                                                      : "";
            item.chargesNote = ddbHtmlToText(jsonString(use, "resetTypeDescription"));
        }
        if (jsonFlag(def, "isContainer")) {
            item.capacity = def.contains("capacityWeight") && def["capacityWeight"].is_number()
                                ? def["capacityWeight"].get<double>()
                                : 0.0;
            item.weightless = def.contains("weightMultiplier") && def["weightMultiplier"].is_number() &&
                              def["weightMultiplier"].get<double>() == 0;
        }
        // Its container: an item's entity id (the character's own id means carried).
        if (i.contains("containerEntityId") && i["containerEntityId"].is_number_integer())
            containerOf.emplace_back(c.items.size(), i["containerEntityId"].get<long long>());
        if (i.contains("id") && i["id"].is_number_integer()) itemIds[i["id"].get<long long>()] = item.name;
        if (!item.name.empty()) c.items.push_back(item);

        if (jsonString(def, "filterType") != "Weapon") continue;
        std::vector<std::string> properties;
        for (const json& p : field(def, "properties")) properties.push_back(toLower(jsonString(p, "name")));
        const auto has = [&properties](const char* p) {
            return std::find(properties.begin(), properties.end(), p) != properties.end();
        };
        const bool ranged = jsonInt(def, "attackType") == 2;
        // Monk weapons (Martial Arts): Dexterity instead of Strength, and the Martial Arts die when it's bigger
        // (#366). 2014: shortswords and simple melee weapons that aren't two-handed or heavy; 2024: simple melee
        // weapons and martial melee weapons with Light.
        const bool martialArts =
            monkLevel > 0 && !ranged &&
            (c.edition == 2024 ? jsonInt(def, "categoryId") == 1 || has("light")
                               : (jsonInt(def, "categoryId") == 1 && !has("two-handed") && !has("heavy")) ||
                                     equalsIgnoreCase(jsonString(def, "type"), "Shortsword"));
        const int abilityBonus = has("finesse") || martialArts ? std::max(mod(Str), mod(Dex))
                                 : ranged                      ? mod(Dex)
                                                               : mod(Str);
        int magic = 0;
        for (const json& gm : field(def, "grantedModifiers"))
            if (jsonString(gm, "type") == "bonus" && jsonString(gm, "subType") == "magic")
                magic += jsonInt(gm, "fixedValue", jsonInt(gm, "value"));
        CharacterAttack attack;
        attack.name = item.name;
        attack.toHit = signedText(abilityBonus + (proficientWith(def) ? prof : 0) + magic);
        std::string dice = jsonString(field(def, "damage"), "diceString");
        if (martialArts) {
            const int die = c.edition == 2024 ? (monkLevel >= 17   ? 12
                                                 : monkLevel >= 11 ? 10
                                                 : monkLevel >= 5  ? 8
                                                                   : 6)
                                              : (monkLevel >= 17   ? 10
                                                 : monkLevel >= 11 ? 8
                                                 : monkLevel >= 5  ? 6
                                                                   : 4);
            if (jsonInt(field(def, "damage"), "diceCount") <= 1 && jsonInt(field(def, "damage"), "diceValue") < die)
                dice = "1d" + std::to_string(die);
        }
        const int damageBonus = abilityBonus + magic;
        attack.damage = dice +
                        (dice.empty()       ? std::to_string(damageBonus)
                         : damageBonus != 0 ? signedText(damageBonus)
                                            : "") +
                        (jsonString(def, "damageType").empty() ? "" : " " + toLower(jsonString(def, "damageType")));
        const int range = jsonInt(def, "range", 5), longRange = jsonInt(def, "longRange", range);
        attack.range = longRange > range ? std::to_string(range) + "/" + std::to_string(longRange) + " ft."
                                         : std::to_string(range) + " ft.";
        std::string props;
        for (const json& p : field(def, "properties")) {
            props += (props.empty() ? "" : ", ") + jsonString(p, "name");
            // Versatile: its two-handed damage beside the one-handed, as D&D Beyond shows both (#492); a Martial
            // Arts die bigger than it wins.
            std::smatch vm;
            const std::string versatileDie = jsonString(p, "notes");
            if (equalsIgnoreCase(jsonString(p, "name"), "Versatile") &&
                std::regex_match(versatileDie, vm, std::regex(R"((\d+)d(\d+))"))) {
                std::string two = versatileDie;
                if (martialArts && std::stoi(vm[1].str()) <= 1 && std::stoi(vm[2].str()) < martialArtsDie(c))
                    two = "1d" + std::to_string(martialArtsDie(c));
                attack.versatile =
                    two + (damageBonus != 0 ? signedText(damageBonus) : "") +
                    (jsonString(def, "damageType").empty() ? "" : " " + toLower(jsonString(def, "damageType")));
            }
        }
        attack.notes = props;
        c.attacks.push_back(attack);
    }
    // Items made in D&D Beyond ("Add custom item") are kept apart from the inventory.
    for (const json& i : field(d, "customItems")) {
        CharacterItem item;
        item.name = jsonString(i, "name");
        if (item.name.empty()) continue;
        item.type = "Custom";
        item.quantity = std::max(1, jsonInt(i, "quantity", 1));
        item.weight = i.contains("weight") && i["weight"].is_number() ? i["weight"].get<double>() : 0.0;
        if (i.contains("cost") && i["cost"].is_number() && i["cost"].get<double>() > 0) {
            std::ostringstream cost;
            cost << i["cost"].get<double>() << " gp";
            item.cost = cost.str();
        }
        item.description = ddbHtmlToText(jsonString(i, "description"));
        item.notes = ddbHtmlToText(jsonString(i, "notes"));
        if (i.contains("containerEntityId") && i["containerEntityId"].is_number_integer())
            containerOf.emplace_back(c.items.size(), i["containerEntityId"].get<long long>());
        c.items.push_back(item);
    }
    for (const auto& [index, id] : containerOf)
        if (const auto it = itemIds.find(id);
            it != itemIds.end() && index < c.items.size() && it->second != c.items[index].name)
            c.items[index].container = it->second;
    const json& coins = field(d, "currencies");
    const char* coinKeys[] = {"cp", "sp", "ep", "gp", "pp"};
    for (std::size_t i = 0; i < 5; ++i) c.coins[i] = jsonInt(coins, coinKeys[i]);

    // Actions (#492, like D&D Beyond's Actions tab): the ones D&D Beyond shows as attacks (displayAsAttack, or with
    // dice or a save) become attack rows, and every action with a short text (Patient Defense, Slow Fall, Ki Points)
    // is listed under its activation with the numbers filled in. Limited uses become resources. An attack's
    // description is kept for its details (a homebrew or picked option has no other text): see the end.
    std::vector<CharacterFeature> attackTexts;
    // The class an action comes from (by its feature), for {{classlevel}} and {{scalevalue}}.
    struct FeatureOf {
        int classLevel = 0;
        std::string scale;
    };
    std::map<long long, FeatureOf> featureClass;
    int topClassLevel = 0;
    for (const json& k : field(d, "classes")) {
        const int level = jsonInt(k, "level");
        topClassLevel = std::max(topClassLevel, level);
        for (const json& f : field(k, "classFeatures")) {
            const json& def = field(f, "definition");
            if (!field(def, "id").is_number_integer()) continue;
            FeatureOf info{level, ""};
            const json& scale = field(f, "levelScale");
            info.scale = jsonString(field(scale, "dice"), "diceString");
            if (info.scale.empty() && jsonInt(scale, "fixedValue") > 0)
                info.scale = std::to_string(jsonInt(scale, "fixedValue"));
            featureClass[def["id"].get<long long>()] = info;
        }
    }
    const int maDie = martialArtsDie(c);
    const int maMod = std::max(mod(Str), mod(Dex));
    static const char* const damageTypes[] = {"",       "bludgeoning", "piercing", "slashing",  "necrotic",
                                              "acid",   "cold",        "fire",     "lightning", "thunder",
                                              "poison", "psychic",     "radiant",  "force"};
    std::set<std::string> listedActions;
    for (const auto& [group, list] : field(d, "actions").items()) {
        if (!list.is_array()) continue;
        for (const json& a : list) {
            const std::string name = jsonString(a, "name");
            if (name.empty()) continue;
            const json& diceJson = field(a, "dice");
            std::string dice = jsonString(diceJson, "diceString");
            const int saveStat = jsonInt(a, "saveStatId");
            const int attackRange = jsonInt(a, "attackTypeRange");
            const bool martial = jsonFlag(a, "isMartialArts") && maDie > 0;
            const int damageType = jsonInt(a, "damageTypeId");
            const json& act = field(a, "activation");
            const int activationType = jsonInt(act, "activationType");
            const json& use = field(a, "limitedUse");
            int uses = jsonInt(use, "maxUses");
            if (jsonFlag(use, "useProficiencyBonus")) uses += prof;
            if (const int stat = jsonInt(use, "statModifierUsesId"); stat > 0 && stat <= 6)
                uses += std::max(1, mod(static_cast<std::size_t>(stat - 1)));
            // A ki feature's damage in words (Water Whip: "your Martial Arts die + your Wisdom modifier, plus an
            // extra 1d10 ... for each additional ki point"): D&D Beyond leaves its dice empty (#489).
            const std::string actionText = ddbHtmlToText(jsonString(a, "description"));
            int textAbility = 0;
            std::string perPoint;
            std::smatch m;
            if (std::regex_search(
                    actionText, m,
                    std::regex(R"(extra (\d+d\d+)[^.]*?for each additional (ki|focus) point)", std::regex::icase)))
                perPoint = "+" + m[1].str() + " per extra " + toLower(m[2].str()) + " point";
            if (!martial && dice.empty() && maDie > 0 &&
                std::regex_search(actionText, std::regex(R"(your martial arts die)", std::regex::icase))) {
                dice = "1d" + std::to_string(maDie);
                if (std::regex_search(
                        actionText, m,
                        std::regex(R"(martial arts die\s*(\+|plus)\s*your (\w+) modifier)", std::regex::icase)))
                    for (int k = 0; k < 6; ++k)
                        if (toLower(m[2].str()) == kAbilityNames[k]) textAbility = k + 1;
            }
            // D&D Beyond's own choice when it makes one (Channel Divinity forces a save but isn't an attack row);
            // older exports without the field: dice or a save.
            const bool asAttack =
                a.contains("displayAsAttack") ? jsonFlag(a, "displayAsAttack") : !dice.empty() || saveStat > 0;
            if (asAttack) {
                CharacterAttack attack;
                attack.name = name;
                const int abilityId =
                    jsonInt(a, "abilityModifierStatId") > 0 ? jsonInt(a, "abilityModifierStatId") : textAbility;
                const int abilityMod =
                    abilityId > 0 && abilityId <= 6 ? mod(static_cast<std::size_t>(abilityId - 1)) : 0;
                // An attack roll first (Fist of Unbroken Air is an unarmed strike that also forces a save, and D&D
                // Beyond shows its +7), then a save, then a fixed to-hit.
                if (attackRange > 0 && field(a, "fixedToHit").is_number()) {
                    attack.toHit = signedText(jsonInt(a, "fixedToHit"));
                } else if (attackRange > 0 && (martial || abilityId > 0)) {
                    // Martial Arts: the better of STR and DEX; otherwise the action's ability (Psychic Blades,
                    // Lightning Launcher: D&D Beyond leaves the to-hit to be worked out, #366).
                    attack.toHit =
                        signedText((martial ? maMod : abilityMod) + (jsonFlag(a, "isProficient") ? prof : 0));
                } else if (saveStat > 0 && saveStat <= 6) {
                    const int dc =
                        field(a, "fixedSaveDc").is_number() ? jsonInt(a, "fixedSaveDc") : 8 + prof + abilityMod;
                    std::string stat = kAbilityKeys[static_cast<std::size_t>(saveStat - 1)];
                    for (auto& ch : stat) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                    attack.toHit = "DC " + std::to_string(dc) + " " + stat;
                } else if (field(a, "fixedToHit").is_number()) {
                    attack.toHit = signedText(jsonInt(a, "fixedToHit"));
                }
                std::string damageDice;
                if (martial) {
                    // Martial Arts (D&D Beyond): the Martial Arts die when there are no dice, plus the better of STR
                    // and DEX on top of any fixed part (Deflect Missiles: 1d10 + 5 + DEX = 1d10+9).
                    const int count = jsonInt(diceJson, "diceCount"), faces = jsonInt(diceJson, "diceValue");
                    const std::string base = count > 0 && faces > 0
                                                 ? std::to_string(count) + "d" + std::to_string(faces)
                                                 : "1d" + std::to_string(maDie);
                    const int bonus = jsonInt(diceJson, "fixedValue") + maMod;
                    damageDice = base + (bonus ? signedText(bonus) : "");
                } else {
                    // The ability modifier on the damage: only when the feature says so ("1d6 plus the ability
                    // modifier you used", "+ your Wisdom modifier"), and never on a bonus-action attack (Psychic
                    // Blades' second blade is a plain 1d4). D&D Beyond's fields are the same either way (#366).
                    damageDice = dice;
                    if (abilityId > 0 && abilityId <= 6 && !dice.empty() && dice.find('+') == std::string::npos &&
                        !(attackRange > 0 && activationType == 3) && damageAddsModifier(actionText) && abilityMod != 0)
                        damageDice += signedText(abilityMod);
                }
                // No dice (an action that only pushes): no damage, not a damage type alone (#489).
                attack.damage = damageDice.empty() ? ""
                                                   : damageDice + (damageType > 0 && damageType < 14
                                                                       ? std::string(" ") + damageTypes[damageType]
                                                                       : "");
                const json& range = field(a, "range");
                if (jsonInt(range, "aoeSize") > 0)
                    attack.range = std::to_string(jsonInt(range, "aoeSize")) + " ft.";
                else if (jsonInt(range, "range") > 0)
                    attack.range = std::to_string(jsonInt(range, "range")) +
                                   (jsonInt(range, "longRange") > jsonInt(range, "range")
                                        ? "/" + std::to_string(jsonInt(range, "longRange"))
                                        : "") +
                                   " ft.";
                else if (attackRange == 1)
                    attack.range = "5 ft.";
                // When it's used: D&D Beyond's activation (1 action, 3 bonus action, 4 reaction, 6 minutes, 7 hours).
                const int actTime = std::max(1, jsonInt(act, "activationTime", 1));
                switch (activationType) {
                case 3: attack.notes = "Bonus action"; break;
                case 4: attack.notes = "Reaction"; break;
                case 6: attack.notes = std::to_string(actTime) + (actTime == 1 ? " minute" : " minutes"); break;
                case 7: attack.notes = std::to_string(actTime) + (actTime == 1 ? " hour" : " hours"); break;
                default: break;
                }
                if (martial) attack.notes += (attack.notes.empty() ? "" : "; ") + std::string("Martial Arts");
                if (!perPoint.empty()) attack.notes += (attack.notes.empty() ? "" : "; ") + perPoint;
                c.attacks.push_back(attack);
                if (!actionText.empty())
                    attackTexts.push_back({name,
                                           group == "race"   ? "Species"
                                           : group == "feat" ? "Feat"
                                                             : "Class",
                                           actionText});
            }
            // Its short text under its activation, like D&D Beyond (once per name: "Unarmed Strike (Dex.)" is the
            // same text as "Unarmed Strike").
            const std::string base = trim(name.substr(0, name.find(" (")));
            std::string snippet = jsonString(a, "snippet");
            if (snippet.empty()) snippet = jsonString(a, "description");
            if (!snippet.empty() && listedActions.insert(toLower(base)).second) {
                FeatureOf from{topClassLevel, ""};
                if (field(a, "componentId").is_number_integer())
                    if (const auto it = featureClass.find(a["componentId"].get<long long>()); it != featureClass.end())
                        from = it->second;
                if (from.scale.empty() && maDie > 0) from.scale = "1d" + std::to_string(maDie);
                SnippetValues values;
                for (std::size_t k = 0; k < 6; ++k) values.mods[k] = mod(k);
                values.prof = prof;
                values.classLevel = from.classLevel;
                values.characterLevel = c.level();
                values.limitedUse = uses;
                values.scale = from.scale;
                CharacterAction action;
                action.name = base;
                action.source = group == "race"   ? "Species"
                                : group == "feat" ? "Feat"
                                : group == "item" ? "Item"
                                                  : "Class";
                action.text = ddbHtmlToText(fillSnippet(snippet, values));
                action.activation = activationType == 1 ? 1 : activationType == 3 ? 2 : activationType == 4 ? 3 : 0;
                c.actions.push_back(action);
            }
            if (uses > 0) {
                CharacterResource r;
                r.name = name;
                r.max = uses;
                r.used = std::clamp(jsonInt(use, "numberUsed"), 0, uses);
                r.shortRest = jsonInt(use, "resetType") == 1;
                c.resources.push_back(r);
            }
        }
    }

    // Features: class features up to the class's level, species traits, feats, background.
    static const std::set<std::string> skipped = {"Hit Points",
                                                  "Proficiencies",
                                                  "Equipment",
                                                  "Ability Score Improvement",
                                                  "Age",
                                                  "Size",
                                                  "Speed",
                                                  "Languages",
                                                  "Creature Type",
                                                  "Ability Score Increases",
                                                  "Ability Score Increase"};
    for (const json& k : field(d, "classes")) {
        const int classLevel = jsonInt(k, "level", 1);
        const std::string className = jsonString(field(k, "definition"), "name");
        for (const json& f : field(k, "classFeatures")) {
            const json& def = field(f, "definition");
            const std::string name = jsonString(def, "name");
            if (jsonInt(def, "requiredLevel", 1) > classLevel || skipped.count(name)) continue;
            std::string text = ddbHtmlToText(jsonString(def, "description"));
            // What it is at this level (Martial Arts "d6", Infuse Item "2 infused items").
            const json& scale = field(f, "levelScale");
            std::string now = jsonString(scale, "description");
            if (now.empty()) now = jsonString(field(scale, "dice"), "diceString");
            if (now.empty() && jsonInt(scale, "fixedValue") > 0) now = std::to_string(jsonInt(scale, "fixedValue"));
            if (!now.empty()) text += (text.empty() ? "" : "\n\n") + std::string("**At your level:** ") + now;
            c.features.push_back({name, className + " " + std::to_string(jsonInt(def, "requiredLevel", 1)), text});
        }
    }
    for (const json& t : field(field(d, "race"), "racialTraits")) {
        const json& def = field(t, "definition");
        const std::string name = jsonString(def, "name");
        if (skipped.count(name)) continue;
        c.features.push_back({name, c.species, ddbHtmlToText(jsonString(def, "description"))});
    }
    for (const json& f : field(d, "feats")) {
        const json& def = field(f, "definition");
        c.features.push_back({jsonString(def, "name"), "Feat", ddbHtmlToText(jsonString(def, "description"))});
    }
    const json& borrowedBg = field(customBg, "featuresBackground"); // the background it is, or one that holds it
    const json& borrowed = jsonString(borrowedBg, "featureName").empty() ? field(borrowedBg, "definition") : borrowedBg;
    if (const json& bg = jsonString(field(field(d, "background"), "definition"), "featureName").empty()
                             ? borrowed
                             : field(field(d, "background"), "definition");
        !jsonString(bg, "featureName").empty())
        c.features.push_back(
            {jsonString(bg, "featureName"), c.background, ddbHtmlToText(jsonString(bg, "featureDescription"))});

    // Picked options (an Elemental Discipline, a Metamagic, a feat's ability): a class pick is a feature of its own
    // under the feature that offers it; a species or feat pick (an ability, mostly) is a line on that feature.
    std::map<long long, std::string> offeredBy;
    const auto idOf = [](const json& def) {
        return def.contains("id") && def["id"].is_number_integer() ? def["id"].get<long long>() : -1LL;
    };
    for (const json& k : field(d, "classes"))
        for (const json& f : field(k, "classFeatures"))
            offeredBy[idOf(field(f, "definition"))] = jsonString(field(f, "definition"), "name");
    for (const json& t : field(field(d, "race"), "racialTraits"))
        offeredBy[idOf(field(t, "definition"))] = jsonString(field(t, "definition"), "name");
    for (const json& f : field(d, "feats"))
        offeredBy[idOf(field(f, "definition"))] = jsonString(field(f, "definition"), "name");
    static const std::regex levelPrefix(R"(^\([^)]*\)\s*)");
    for (const auto& [group, list] : field(d, "options").items()) {
        if (!list.is_array()) continue;
        for (const json& o : list) {
            const json& def = field(o, "definition");
            const std::string name = std::regex_replace(jsonString(def, "name"), levelPrefix, "");
            const std::string text = ddbHtmlToText(jsonString(def, "description"));
            const long long component = o.contains("componentId") && o["componentId"].is_number_integer()
                                            ? o["componentId"].get<long long>()
                                            : -1;
            const auto from = offeredBy.find(component);
            const std::string offer = from != offeredBy.end() ? from->second : "";
            if (name.empty()) continue;
            if (group == "class") {
                if (std::none_of(c.features.begin(), c.features.end(), [&](const auto& f) { return f.name == name; }))
                    c.features.push_back({name, offer.empty() ? "Class" : offer, text});
            } else if (const auto at = std::find_if(c.features.begin(), c.features.end(),
                                                    [&](const auto& f) { return !offer.empty() && f.name == offer; });
                       at != c.features.end()) {
                at->text += (at->text.empty() ? "" : "\n\n") + std::string("**Chosen:** ") + name;
            }
        }
    }

    // The Background tab: characteristics, traits and connections.
    const auto any = [&d](const char* key) {
        if (!d.contains(key) || d[key].is_null()) return std::string();
        if (d[key].is_number()) return std::to_string(d[key].get<long long>());
        return d[key].is_string() ? trim(d[key].get<std::string>()) : std::string();
    };
    auto& det = c.details;
    det.gender = any("gender");
    det.eyes = any("eyes");
    det.hair = any("hair");
    det.skin = any("skin");
    det.age = any("age");
    det.height = any("height");
    det.weight = any("weight");
    det.faith = any("faith");
    const json& traits = field(d, "traits");
    det.traits = jsonString(traits, "personalityTraits");
    det.ideals = jsonString(traits, "ideals");
    det.bonds = jsonString(traits, "bonds");
    det.flaws = jsonString(traits, "flaws");
    det.appearance = jsonString(traits, "appearance");
    const json& n = field(d, "notes");
    det.backstory = jsonString(n, "backstory");
    det.allies = jsonString(n, "allies");
    det.enemies = jsonString(n, "enemies");
    det.organizations = jsonString(n, "organizations");
    // The rest of the notes tab as sections of the player's notes.
    std::string notes;
    const auto section = [&notes](const char* title, const std::string& value) {
        if (value.empty()) return;
        notes += std::string("## ") + title + "\n\n" + value + "\n\n";
    };
    section("Possessions", jsonString(n, "personalPossessions"));
    section("Other Holdings", jsonString(n, "otherHoldings"));
    section("Other Notes", jsonString(n, "otherNotes"));
    while (!notes.empty() && notes.back() == '\n') notes.pop_back();
    c.notes = notes;
    // A sense a species trait gives without a modifier (some species, homebrew): "Darkvision" with "60 feet" in its
    // text.
    for (const char* sense : {"Darkvision", "Blindsight", "Tremorsense", "Truesight"}) {
        const bool known =
            std::any_of(c.senses.begin(), c.senses.end(), [&](const std::string& v) { return v.rfind(sense, 0) == 0; });
        if (known) continue;
        for (const auto& f : c.features) {
            if (f.name != sense) continue;
            std::smatch range;
            if (std::regex_search(f.text, range, std::regex(R"((\d+)[ -](?:feet|foot|ft))")))
                c.senses.push_back(std::string(sense) + " " + range[1].str() + " ft.");
            break;
        }
    }
    // What the species and the background gave (D&D Beyond says each modifier's source), so Manage character can
    // take it back when either changes.
    {
        json origin = json::object();
        for (const auto& [group, key, name] :
             {std::tuple<const char*, const char*, std::string>{"race", "species", c.species},
              {"background", "background", c.background}}) {
            if (name.empty()) continue;
            json rec{{"name", name},
                     {"skills", json::array()},
                     {"tools", json::array()},
                     {"languages", json::array()},
                     {"weapons", json::array()},
                     {"bonus", json::object()},
                     {"features", json::array()},
                     {"feat", ""},
                     {"spells", json::array()}};
            const auto push = [](json& list, const std::string& v) {
                if (!v.empty() && std::find(list.begin(), list.end(), v) == list.end()) list.push_back(v);
            };
            for (const auto& m : mods) {
                if (m.group != group) continue;
                const std::string label = m.name.empty() ? titleCase(m.subType) : m.name;
                if (m.type == "proficiency" || m.type == "expertise") {
                    if (m.subType.rfind("choose-", 0) == 0 || m.subType.find("saving-throws") != std::string::npos)
                        continue;
                    if (skillSlugs.count(m.subType))
                        push(rec["skills"], skillName(m.subType));
                    else if (std::find(c.toolProficiencies.begin(), c.toolProficiencies.end(), label) !=
                             c.toolProficiencies.end())
                        push(rec["tools"], label);
                    else if (std::find(c.weaponProficiencies.begin(), c.weaponProficiencies.end(), label) !=
                             c.weaponProficiencies.end())
                        push(rec["weapons"], label);
                } else if (m.type == "language") {
                    push(rec["languages"], label);
                } else if (m.type == "bonus") {
                    for (std::size_t i = 0; i < 6; ++i)
                        if (m.subType == std::string(kAbilityNames[i]) + "-score")
                            rec["bonus"][kAbilityKeys[i]] = rec["bonus"].value(kAbilityKeys[i], 0) + m.value;
                } else if ((m.type == "set-base" || m.type == "sense") && m.subType == "darkvision" && m.value > 0) {
                    rec["darkvision"] = m.value;
                }
            }
            for (const auto& f : c.features)
                if (f.source == name) push(rec["features"], f.name);
            for (const json& sp : field(field(d, "spells"), group))
                push(rec["spells"], jsonString(field(sp, "definition"), "name"));
            if (group == std::string("race")) {
                rec["speed"] = jsonInt(field(field(field(d, "race"), "weightSpeeds"), "normal"), "walk", 30);
                if (!rec.contains("darkvision")) rec["darkvision"] = 0;
            }
            origin[key] = rec;
        }
        // The base scores and the score bonuses of class levels and feats (Ability Score Improvements), so
        // Manage character's abilities show the base apart from the bonuses.
        json base = json::array(), improvements = json::object();
        for (std::size_t i = 0; i < 6; ++i) {
            int v = 10;
            for (const json& st : field(d, "stats"))
                if (jsonInt(st, "id") == static_cast<int>(i) + 1) v = jsonInt(st, "value", 10);
            base.push_back(v);
            int bonus = 0;
            for (const auto& m : mods)
                if ((m.group == "class" || m.group == "feat") && m.type == "bonus" &&
                    m.subType == std::string(kAbilityNames[i]) + "-score")
                    bonus += m.value;
            if (bonus) improvements[kAbilityKeys[i]] = bonus;
        }
        origin["base"] = base;
        origin["improvements"] = {{"bonus", improvements}};
        c.origin = origin.dump();
    }

    // Attacks no feature explains (Fist of Unbroken Air, an Elemental Discipline): D&D Beyond's text as a feature.
    for (auto& f : attackTexts)
        if (!featureForAttack(c, f.name)) c.features.push_back(std::move(f));
    return c;
}

Character reimportedFromDdb(const Character& current, const Character& fresh) {
    Character c = fresh;
    c.name = current.name;
    c.file = current.file;
    if (c.ddbId.empty()) c.ddbId = current.ddbId;
    c.playerToken = current.playerToken;
    c.pcNote = current.pcNote;
    if (!current.player.empty()) c.player = current.player;
    if (!current.portrait.empty()) c.portrait = current.portrait;
    if (!current.notes.empty()) c.notes = current.notes;
    c.dmNotes = current.dmNotes;
    c.journal = current.journal;
    c.customRolls = current.customRolls;
    c.diceColor = current.diceColor;
    c.trackAmmo = current.trackAmmo;
    c.companions = current.companions;
    c.infusions = current.infusions;
    c.masteries = current.masteries;
    c.spellList = current.spellList;
    c.settings = current.settings;
    c.playerChanges = current.playerChanges;
    c.snapshots = current.snapshots;
    return c;
}

} // namespace dnd
