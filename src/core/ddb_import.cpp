#include "core/ddb_import.h"

#include "core/campaign.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>

namespace dnd {

using nlohmann::json;

namespace {

// D&D Beyond can list the same spell twice for one source (an Air Genasi's Feather Fall and
// Levitate): keep one.
void addSpellOnce(Character& c, const CharacterSpell& spell) {
    for (const auto& s : c.spells)
        if (s.level == spell.level && s.source == spell.source && equalsIgnoreCase(s.name, spell.name)) return;
    c.spells.push_back(spell);
}

const char* const kAbilityNames[6] = {"strength", "dexterity", "constitution", "intelligence", "wisdom", "charisma"};

std::string str(const json& j, const char* key) {
    return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : "";
}
int num(const json& j, const char* key, int fallback = 0) {
    if (!j.is_object() || !j.contains(key)) return fallback;
    const json& v = j[key];
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_number()) return static_cast<int>(v.get<double>());
    return fallback;
}
bool flag(const json& j, const char* key) {
    return j.is_object() && j.contains(key) && j[key].is_boolean() && j[key].get<bool>();
}
const json& field(const json& j, const char* key) {
    static const json null;
    return j.is_object() && j.contains(key) ? j[key] : null;
}
std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string signedText(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }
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
    const std::string low = lower(inner);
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
            std::string tag = lower(html.substr(i + 1, end - i - 1));
            const bool closing = !tag.empty() && tag[0] == '/';
            if (closing) tag.erase(0, 1);
            tag = tag.substr(0, tag.find_first_of(" /"));
            if (tag == "table" && !closing) { // the whole table at once, as markdown
                const auto close = lower(html).find("</table>", end);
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
    c.name = str(d, "name");
    c.player = str(d, "username");
    if (d.contains("id") && d["id"].is_number_integer()) c.ddbId = std::to_string(d["id"].get<long long>());
    c.species = str(field(d, "race"), "fullName");
    c.background = str(field(field(d, "background"), "definition"), "name");
    static const char* const alignments[] = {
        "",        "Lawful Good",     "Neutral Good", "Chaotic Good", "Lawful Neutral",
        "Neutral", "Chaotic Neutral", "Lawful Evil",  "Neutral Evil", "Chaotic Evil"};
    const int alignment = num(d, "alignmentId");
    if (alignment > 0 && alignment < 10) c.alignment = alignments[alignment];
    c.experience = num(d, "currentXp");
    c.portrait = str(field(d, "decorations"), "avatarUrl");

    // Classes (the starting class first, as DDB lists it).
    std::map<long long, std::string> classById;
    std::set<int> startingClassFeatures, otherClassFeatures;
    int spellAbility = -1;
    c.edition = 2014;
    for (const json& k : field(d, "classes")) {
        const json& def = field(k, "definition");
        CharacterClass cc;
        cc.name = str(def, "name");
        cc.subclass = str(field(k, "subclassDefinition"), "name");
        cc.level = std::clamp(num(k, "level", 1), 1, 20);
        cc.hitDie = num(def, "hitDice", 8);
        cc.hitDiceUsed = std::clamp(num(k, "hitDiceUsed"), 0, cc.level);
        if (field(k, "id").is_number_integer()) classById[k["id"].get<long long>()] = cc.name;
        for (const json& f : field(k, "classFeatures"))
            (flag(k, "isStartingClass") ? startingClassFeatures : otherClassFeatures)
                .insert(num(field(f, "definition"), "id"));
        for (const json& s : field(def, "sources"))
            if (num(s, "sourceId") == 145 || num(s, "sourceId") == 148) c.edition = 2024; // 2024 PHB / free rules
        if (spellAbility < 0 && flag(def, "canCastSpells") && num(def, "spellCastingAbilityId") > 0)
            spellAbility = num(def, "spellCastingAbilityId") - 1;
        if (flag(k, "isStartingClass"))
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
        if (flag(i, "equipped") && (!flag(def, "canAttune") || flag(i, "isAttuned")))
            activeItems.insert(num(def, "id"));
    }

    // Modifiers that apply.
    std::vector<Modifier> mods;
    for (const auto& [group, list] : field(d, "modifiers").items()) {
        if (!list.is_array()) continue;
        for (const json& m : list) {
            Modifier mod{str(m, "type"),
                         str(m, "subType"),
                         str(m, "friendlySubtypeName"),
                         num(m, "fixedValue", num(m, "value")),
                         num(m, "componentId"),
                         group,
                         ""};
            mod.restriction = str(m, "restriction");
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
            if (num(s, "id") == static_cast<int>(i) + 1) base = num(s, "value", 10);
        for (const json& s : field(d, "bonusStats"))
            if (num(s, "id") == static_cast<int>(i) + 1) bonus = num(s, "value", 0);
        for (const json& s : field(d, "overrideStats"))
            if (num(s, "id") == static_cast<int>(i) + 1 && s["value"].is_number()) override = num(s, "value");
        int score = base + bonus + sumBonus(std::string(kAbilityNames[i]) + "-score");
        for (const auto& m : mods)
            if (m.type == "set" && m.subType == std::string(kAbilityNames[i]) + "-score")
                score = std::max(score, m.value);
        c.abilities[i] = override ? *override : score;
    }

    // Proficiencies.
    std::set<std::string> skillSlugs;
    for (const auto& s : characterSkills()) {
        std::string slug = lower(s.name);
        std::replace(slug.begin(), slug.end(), ' ', '-');
        skillSlugs.insert(slug);
    }
    const auto skillName = [](const std::string& slug) {
        for (const auto& s : characterSkills()) {
            std::string n = lower(s.name);
            std::replace(n.begin(), n.end(), ' ', '-');
            if (n == slug) return std::string(s.name);
        }
        return std::string();
    };
    const auto addUnique = [](std::vector<std::string>& list, const std::string& value) {
        if (!value.empty() && std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
    };
    const auto setSkill = [&c](const std::string& name, int level) {
        for (auto& [n, l] : c.skills)
            if (n == name) {
                l = std::max(l, level);
                return;
            }
        c.skills.emplace_back(name, level);
    };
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
                         s == "bagpipes" || s == "drum" || s == "dulcimer" || s == "flute" || s == "lute" ||
                         s == "lyre" || s == "horn" || s == "pan-flute" || s == "shawm" || s == "viol" ||
                         s.find("vehicles") != std::string::npos)
                    addUnique(c.toolProficiencies, name);
                else
                    addUnique(c.weaponProficiencies, name);
            }
        } else if (m.type == "half-proficiency" && m.subType == "ability-checks") {
            c.jackOfAllTrades = true;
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
        } else if (m.type == "sense" && m.value > 0) {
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
        const std::string name = str(p, "name");
        const int type = num(p, "type"); // 1 skill, 2 tool, 3 language, 4 armor, 5 weapon
        if (type == 3)
            addUnique(c.languages, name);
        else if (type == 4)
            addUnique(c.armorProficiencies, name);
        else if (type == 5)
            addUnique(c.weaponProficiencies, name);
        else if (type == 2)
            addUnique(c.toolProficiencies, name);
        else if (type == 1 && !skillName(lower(name)).empty())
            setSkill(skillName(lower(name)), 1);
    }
    for (const json& s : field(d, "customSenses"))
        if (num(s, "distance") > 0)
            c.senses.push_back(str(s, "name") + " " + std::to_string(num(s, "distance")) + " ft.");

    const int level = c.level();
    const int prof = c.proficiencyBonus();
    const auto mod = [&c](std::size_t i) { return abilityMod(c.abilities[i]); };

    // Hit points.
    if (field(d, "overrideHitPoints").is_number()) {
        c.maxHp = num(d, "overrideHitPoints");
    } else {
        c.maxHp = num(d, "baseHitPoints", 1) + num(d, "bonusHitPoints") + mod(Con) * level +
                  sumBonus("hit-points-per-level") * level + sumBonus("hit-points");
    }
    c.maxHp = std::max(1, c.maxHp);
    c.hp = std::clamp(c.maxHp - num(d, "removedHitPoints"), 0, c.maxHp);
    c.tempHp = std::max(0, num(d, "temporaryHitPoints"));

    // Armor class from what's worn.
    int armorBase = 0, shield = 0;
    int armorType = 0; // 1 light, 2 medium, 3 heavy
    for (const json& i : field(d, "inventory")) {
        const json& def = field(i, "definition");
        if (!flag(i, "equipped") || !def.contains("armorClass") || !def["armorClass"].is_number()) continue;
        const int type = num(def, "armorTypeId");
        if (type == 4)
            shield = std::max(shield, num(def, "armorClass"));
        else if (type >= 1 && type <= 3 && num(def, "armorClass") > armorBase) {
            armorBase = num(def, "armorClass");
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
    c.speed = num(field(field(field(d, "race"), "weightSpeeds"), "normal"), "walk", 30) + sumBonus("speed") +
              sumBonus("speed-walking");
    if (const int bonus = sumBonus("initiative"); bonus != 0) c.initiativeOverride = c.initiative() + bonus;
    if (const int bonus = sumBonus("passive-perception"); bonus != 0)
        c.passivePerceptionOverride = c.passivePerception() + bonus;

    // Live state.
    c.deathSaveSuccesses = num(field(d, "deathSaves"), "successCount");
    c.deathSaveFailures = num(field(d, "deathSaves"), "failCount");
    c.inspiration = flag(d, "inspiration");
    static const char* const conditions[] = {
        "",          "Blinded",   "Charmed",   "Deafened", "Exhaustion", "Frightened", "Grappled", "Incapacitated",
        "Invisible", "Paralyzed", "Petrified", "Poisoned", "Prone",      "Restrained", "Stunned",  "Unconscious"};
    for (const json& cond : field(d, "conditions")) {
        const int id = num(cond, "id");
        if (id <= 0 || id > 15) continue;
        std::string name = conditions[id];
        if (id == 4 && num(cond, "level") > 0) name += " " + std::to_string(num(cond, "level"));
        c.conditions.push_back(name);
    }

    // Spell slots: DDB stores only what's used, so the slots come from the class levels.
    {
        int casterLevel = 0, casterClasses = 0;
        std::string singleClass;
        for (const auto& k : c.classes) {
            const std::string n = lower(k.name), sub = lower(k.subclass);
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
            const int lvl = num(s, "level");
            if (lvl >= 1 && lvl <= 9) {
                const auto idx = static_cast<std::size_t>(lvl - 1);
                c.slotsMax[idx] = std::max(c.slotsMax[idx], num(s, "available"));
                c.slotsUsed[idx] = std::clamp(num(s, "used"), 0, c.slotsMax[idx]);
            }
        }
        for (const json& s : field(d, "pactMagic"))
            if (num(s, "level") == c.pactLevel) c.pactUsed = std::clamp(num(s, "used"), 0, c.pactSlots);
    }

    // Spells.
    for (const json& group : field(d, "classSpells")) {
        const long long classId =
            field(group, "characterClassId").is_number_integer() ? group["characterClassId"].get<long long>() : 0;
        const std::string source = classById.count(classId) ? classById[classId] : "";
        for (const json& s : field(group, "spells")) {
            CharacterSpell spell;
            spell.name = str(field(s, "definition"), "name");
            spell.level = num(field(s, "definition"), "level");
            spell.prepared = flag(s, "prepared") || spell.level == 0;
            spell.alwaysPrepared = flag(s, "alwaysPrepared");
            spell.source = source;
            if (!spell.name.empty()) addSpellOnce(c, spell);
        }
    }
    for (const auto& [group, list] : field(d, "spells").items()) {
        if (!list.is_array()) continue;
        for (const json& s : list) {
            CharacterSpell spell;
            spell.name = str(field(s, "definition"), "name");
            spell.level = num(field(s, "definition"), "level");
            spell.prepared = true;
            spell.alwaysPrepared = true;
            spell.source = titleCase(group);
            if (!spell.name.empty()) addSpellOnce(c, spell);
        }
    }

    // Items, coins and weapon attacks.
    const auto proficientWith = [&c](const json& def) {
        const int category = num(def, "categoryId"); // 1 simple, 2 martial
        for (const auto& p : c.weaponProficiencies) {
            const std::string l = lower(p);
            if ((category == 1 && l == "simple weapons") || (category == 2 && l == "martial weapons")) return true;
            if (l == lower(str(def, "type")) || l == lower(str(def, "name"))) return true;
        }
        return false;
    };
    std::vector<std::pair<std::size_t, long long>> containerOf; // item index -> container entity id
    std::map<long long, std::string> itemIds;
    for (const json& i : field(d, "inventory")) {
        const json& def = field(i, "definition");
        CharacterItem item;
        item.name = str(def, "name");
        item.quantity = std::max(1, num(i, "quantity", 1));
        item.weight = def.contains("weight") && def["weight"].is_number() ? def["weight"].get<double>() : 0.0;
        item.equipped = flag(i, "equipped");
        item.attuned = flag(i, "isAttuned");
        item.needsAttunement = flag(def, "canAttune");
        item.attunementNote = ddbHtmlToText(str(def, "attunementDescription"));
        const std::string filter = str(def, "filterType"), type = str(def, "type");
        item.type = (filter == "Weapon" || filter == "Armor") && !type.empty() && lower(type) != lower(filter)
                        ? filter + " (" + lower(type) + ")"
                    : !type.empty() ? type
                                    : filter;
        item.rarity = str(def, "rarity");
        for (const json& p : field(def, "properties"))
            if (!str(p, "name").empty()) item.properties += (item.properties.empty() ? "" : ", ") + str(p, "name");
        if (def.contains("cost") && def["cost"].is_number() && def["cost"].get<double>() > 0) {
            std::ostringstream cost;
            cost << def["cost"].get<double>() << " gp";
            item.cost = cost.str();
        }
        item.description = ddbHtmlToText(str(def, "description"));
        if (flag(def, "isContainer")) {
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

        if (str(def, "filterType") != "Weapon") continue;
        std::vector<std::string> properties;
        for (const json& p : field(def, "properties")) properties.push_back(lower(str(p, "name")));
        const auto has = [&properties](const char* p) {
            return std::find(properties.begin(), properties.end(), p) != properties.end();
        };
        const bool ranged = num(def, "attackType") == 2;
        const int abilityBonus = has("finesse") ? std::max(mod(Str), mod(Dex)) : ranged ? mod(Dex) : mod(Str);
        int magic = 0;
        for (const json& gm : field(def, "grantedModifiers"))
            if (str(gm, "type") == "bonus" && str(gm, "subType") == "magic")
                magic += num(gm, "fixedValue", num(gm, "value"));
        CharacterAttack attack;
        attack.name = item.name;
        attack.toHit = signedText(abilityBonus + (proficientWith(def) ? prof : 0) + magic);
        const std::string dice = str(field(def, "damage"), "diceString");
        const int damageBonus = abilityBonus + magic;
        attack.damage = dice +
                        (dice.empty()       ? std::to_string(damageBonus)
                         : damageBonus != 0 ? signedText(damageBonus)
                                            : "") +
                        (str(def, "damageType").empty() ? "" : " " + lower(str(def, "damageType")));
        const int range = num(def, "range", 5), longRange = num(def, "longRange", range);
        attack.range = longRange > range ? std::to_string(range) + "/" + std::to_string(longRange) + " ft."
                                         : std::to_string(range) + " ft.";
        std::string props;
        for (const json& p : field(def, "properties")) props += (props.empty() ? "" : ", ") + str(p, "name");
        attack.notes = props;
        c.attacks.push_back(attack);
    }
    for (const auto& [index, id] : containerOf)
        if (const auto it = itemIds.find(id);
            it != itemIds.end() && index < c.items.size() && it->second != c.items[index].name)
            c.items[index].container = it->second;
    const json& coins = field(d, "currencies");
    const char* coinKeys[] = {"cp", "sp", "ep", "gp", "pp"};
    for (std::size_t i = 0; i < 5; ++i) c.coins[i] = num(coins, coinKeys[i]);

    // Actions: save or damage actions become attacks, limited uses become resources.
    for (const auto& [group, list] : field(d, "actions").items()) {
        if (!list.is_array()) continue;
        for (const json& a : list) {
            const std::string name = str(a, "name");
            const std::string dice = str(field(a, "dice"), "diceString");
            const int saveStat = num(a, "saveStatId");
            if (!dice.empty() || saveStat > 0) {
                CharacterAttack attack;
                attack.name = name;
                const int abilityId = num(a, "abilityModifierStatId");
                if (saveStat > 0 && saveStat <= 6) {
                    const int dc = field(a, "fixedSaveDc").is_number()
                                       ? num(a, "fixedSaveDc")
                                       : 8 + prof + (abilityId > 0 ? mod(static_cast<std::size_t>(abilityId - 1)) : 0);
                    std::string stat = kAbilityKeys[static_cast<std::size_t>(saveStat - 1)];
                    for (auto& ch : stat) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                    attack.toHit = "DC " + std::to_string(dc) + " " + stat;
                } else if (field(a, "fixedToHit").is_number()) {
                    attack.toHit = signedText(num(a, "fixedToHit"));
                }
                static const char* const damageTypes[] = {"",       "bludgeoning", "piercing", "slashing",  "necrotic",
                                                          "acid",   "cold",        "fire",     "lightning", "thunder",
                                                          "poison", "psychic",     "radiant",  "force"};
                const int damageType = num(a, "damageTypeId");
                attack.damage =
                    dice + (damageType > 0 && damageType < 14 ? std::string(" ") + damageTypes[damageType] : "");
                const json& range = field(a, "range");
                if (num(range, "aoeSize") > 0)
                    attack.range = std::to_string(num(range, "aoeSize")) + " ft.";
                else if (num(range, "range") > 0)
                    attack.range = std::to_string(num(range, "range")) + " ft.";
                c.attacks.push_back(attack);
            }
            const json& use = field(a, "limitedUse");
            if (use.is_object()) {
                int max = num(use, "maxUses");
                if (flag(use, "useProficiencyBonus")) max += prof;
                if (const int stat = num(use, "statModifierUsesId"); stat > 0 && stat <= 6)
                    max += std::max(1, mod(static_cast<std::size_t>(stat - 1)));
                if (max > 0) {
                    CharacterResource r;
                    r.name = name;
                    r.max = max;
                    r.used = std::clamp(num(use, "numberUsed"), 0, max);
                    r.shortRest = num(use, "resetType") == 1;
                    c.resources.push_back(r);
                }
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
        const int classLevel = num(k, "level", 1);
        const std::string className = str(field(k, "definition"), "name");
        for (const json& f : field(k, "classFeatures")) {
            const json& def = field(f, "definition");
            const std::string name = str(def, "name");
            if (num(def, "requiredLevel", 1) > classLevel || skipped.count(name)) continue;
            c.features.push_back({name, className + " " + std::to_string(num(def, "requiredLevel", 1)),
                                  ddbHtmlToText(str(def, "description"))});
        }
    }
    for (const json& t : field(field(d, "race"), "racialTraits")) {
        const json& def = field(t, "definition");
        const std::string name = str(def, "name");
        if (skipped.count(name)) continue;
        c.features.push_back({name, c.species, ddbHtmlToText(str(def, "description"))});
    }
    for (const json& f : field(d, "feats")) {
        const json& def = field(f, "definition");
        c.features.push_back({str(def, "name"), "Feat", ddbHtmlToText(str(def, "description"))});
    }
    if (const json& bg = field(field(d, "background"), "definition"); !str(bg, "featureName").empty())
        c.features.push_back({str(bg, "featureName"), c.background, ddbHtmlToText(str(bg, "featureDescription"))});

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
    det.traits = str(traits, "personalityTraits");
    det.ideals = str(traits, "ideals");
    det.bonds = str(traits, "bonds");
    det.flaws = str(traits, "flaws");
    det.appearance = str(traits, "appearance");
    const json& n = field(d, "notes");
    det.backstory = str(n, "backstory");
    det.allies = str(n, "allies");
    det.enemies = str(n, "enemies");
    det.organizations = str(n, "organizations");
    // The rest of the notes tab as sections of the player's notes.
    std::string notes;
    const auto section = [&notes](const char* title, const std::string& value) {
        if (value.empty()) return;
        notes += std::string("## ") + title + "\n\n" + value + "\n\n";
    };
    section("Possessions", str(n, "personalPossessions"));
    section("Other Holdings", str(n, "otherHoldings"));
    section("Other Notes", str(n, "otherNotes"));
    while (!notes.empty() && notes.back() == '\n') notes.pop_back();
    c.notes = notes;
    return c;
}

} // namespace dnd
