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

std::string capitalize(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

std::string join(const std::vector<std::string>& items, const std::string& sep = ", ") {
    std::string out;
    for (const auto& i : items) {
        if (!out.empty()) out += sep;
        out += i;
    }
    return out;
}

// [{"common": true, "elvish": true, "anyStandard": 1}] -> "Common, Elvish, any 1 other language".
std::string flagNames(const json& list, const std::string& word) {
    if (!list.is_array() || list.empty() || !list[0].is_object()) return "";
    std::vector<std::string> out, choices; // named ones first, then "any 1 other language"
    for (auto it = list[0].begin(); it != list[0].end(); ++it) {
        if (it.value() == true) {
            out.push_back(capitalize(it.key().substr(0, it.key().find('|'))));
        } else if (it.value().is_number_integer() && it.key().rfind("any", 0) == 0) {
            const int n = it.value().get<int>();
            choices.push_back("any " + std::to_string(n) + " other " + word + (n == 1 ? "" : "s"));
        } else if (it.key() == "choose" && it.value().is_object()) {
            std::vector<std::string> from;
            for (const auto& x : it.value().value("from", json::array()))
                if (x.is_string()) from.push_back(capitalize(x.get<std::string>()));
            choices.push_back("choose " + std::to_string(it.value().value("count", 1)) + " from " + join(from));
        }
    }
    out.insert(out.end(), choices.begin(), choices.end());
    return join(out);
}

std::string ordinal(int n) {
    const char* suffix = n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th";
    return std::to_string(n) + suffix;
}

std::string abilityName(const std::string& code) {
    static const std::map<std::string, std::string> names = {{"str", "Strength"},     {"dex", "Dexterity"},
                                                             {"con", "Constitution"}, {"int", "Intelligence"},
                                                             {"wis", "Wisdom"},       {"cha", "Charisma"}};
    const auto it = names.find(code);
    return it == names.end() ? code : it->second;
}

// Text of a table cell or other inline entry.
std::string inlineText(const json& e) {
    if (e.is_string()) return e.get<std::string>();
    if (e.is_number()) return e.dump();
    if (e.is_array()) {
        std::vector<std::string> parts;
        for (const auto& x : e) parts.push_back(inlineText(x));
        return join(parts, " ");
    }
    if (!e.is_object()) return "";
    if (jsonText(e, "type") == "cell" && e.contains("roll")) {
        const json& r = e["roll"];
        if (r.contains("exact")) return std::to_string(jsonInt(r, "exact"));
        const int lo = jsonInt(r, "min"), hi = jsonInt(r, "max");
        return lo == hi ? std::to_string(lo) : std::to_string(lo) + "-" + std::to_string(hi);
    }
    std::string text = jsonText(e, "name");
    if (e.contains("entry")) text += (text.empty() ? "" : ". ") + inlineText(e["entry"]);
    if (e.contains("entries")) text += (text.empty() ? "" : ". ") + inlineText(e["entries"]);
    if (e.contains("text")) text += inlineText(e["text"]);
    return text;
}

void parseInto(const json& e, std::vector<EntryNode>& out);

EntryNode paragraph(std::string text) {
    EntryNode n;
    n.kind = EntryNode::Kind::Paragraph;
    n.text = std::move(text);
    return n;
}

void parseChildren(const json& e, EntryNode& node) {
    if (e.contains("entries")) parseInto(e["entries"], node.children);
    if (e.contains("entry")) parseInto(e["entry"], node.children);
}

void parseInto(const json& e, std::vector<EntryNode>& out) {
    if (e.is_string()) {
        out.push_back(paragraph(e.get<std::string>()));
        return;
    }
    if (e.is_array()) {
        for (const auto& x : e) parseInto(x, out);
        return;
    }
    if (!e.is_object()) return;
    const std::string type = jsonText(e, "type", "entries");
    if (type == "entries" || type == "section" || type == "variant" || type == "variantSub" || type == "optfeature") {
        EntryNode n;
        n.kind = EntryNode::Kind::Section;
        n.name = jsonText(e, "name");
        parseChildren(e, n);
        if (n.name.empty()) // unnamed groups: inline their children
            for (auto& c : n.children) out.push_back(std::move(c));
        else
            out.push_back(std::move(n));
    } else if (type == "list" || type == "options") {
        EntryNode n;
        n.kind = EntryNode::Kind::List;
        for (const auto& item : e.value("items", e.value("entries", json::array()))) {
            if (item.is_object() && (jsonText(item, "type") == "item" || jsonText(item, "type") == "itemSub") &&
                item.contains("name")) {
                std::vector<EntryNode> inner;
                if (item.contains("entry")) parseInto(item["entry"], inner);
                if (item.contains("entries")) parseInto(item["entries"], inner);
                std::string first = inner.empty() || inner[0].kind != EntryNode::Kind::Paragraph ? "" : inner[0].text;
                EntryNode li = paragraph("{@b " + jsonText(item, "name") + "} " + first);
                n.children.push_back(std::move(li));
                for (std::size_t k = first.empty() ? 0 : 1; k < inner.size(); ++k)
                    n.children.push_back(std::move(inner[k]));
            } else {
                std::vector<EntryNode> inner;
                parseInto(item, inner);
                for (auto& c : inner) n.children.push_back(std::move(c));
            }
        }
        out.push_back(std::move(n));
    } else if (type == "item" || type == "itemSub" || type == "itemSpell") {
        std::vector<EntryNode> inner;
        if (e.contains("entry")) parseInto(e["entry"], inner);
        if (e.contains("entries")) parseInto(e["entries"], inner);
        const std::string first = inner.empty() || inner[0].kind != EntryNode::Kind::Paragraph ? "" : inner[0].text;
        out.push_back(paragraph("{@b " + jsonText(e, "name") + "} " + first));
        for (std::size_t k = first.empty() ? 0 : 1; k < inner.size(); ++k) out.push_back(std::move(inner[k]));
    } else if (type == "table") {
        EntryNode n;
        n.kind = EntryNode::Kind::Table;
        n.caption = jsonText(e, "caption");
        for (const auto& c : e.value("colLabels", json::array())) n.columns.push_back(inlineText(c));
        for (const auto& row : e.value("rows", json::array())) {
            std::vector<std::string> cells;
            const json& r = row.is_object() && row.contains("row") ? row["row"] : row;
            if (r.is_array())
                for (const auto& cell : r) cells.push_back(inlineText(cell));
            n.rows.push_back(std::move(cells));
        }
        out.push_back(std::move(n));
    } else if (type == "tableGroup") {
        for (const auto& t : e.value("tables", json::array())) parseInto(t, out);
    } else if (type == "inset" || type == "insetReadaloud") {
        EntryNode n;
        n.kind = EntryNode::Kind::Inset;
        n.name = jsonText(e, "name");
        if (type == "insetReadaloud") n.meta = R"({"readaloud":true})";
        parseChildren(e, n);
        out.push_back(std::move(n));
    } else if (type == "quote") {
        EntryNode n;
        n.kind = EntryNode::Kind::Quote;
        n.text = jsonText(e, "by");
        parseChildren(e, n);
        out.push_back(std::move(n));
    } else if (type == "inline" || type == "inlineBlock") {
        out.push_back(paragraph(inlineText(e.value("entries", json::array()))));
    } else if (type == "abilityDc" || type == "abilityAttackMod") {
        std::vector<std::string> abilities;
        for (const auto& a : e.value("attributes", json::array()))
            if (a.is_string()) abilities.push_back(abilityName(a.get<std::string>()));
        const std::string what = type == "abilityDc"
                                     ? jsonText(e, "name") + " save DC = 8 + your proficiency bonus + your "
                                     : jsonText(e, "name") + " attack modifier = your proficiency bonus + your ";
        out.push_back(paragraph("{@b " + what + join(abilities, " or ") + " modifier}"));
    } else if (type == "refOptionalfeature" || type == "refClassFeature" || type == "refSubclassFeature" ||
               type == "refFeat") {
        std::string ref = jsonText(e, "optionalfeature",
                                   jsonText(e, "classFeature", jsonText(e, "subclassFeature", jsonText(e, "feat"))));
        ref = ref.substr(0, ref.find('|'));
        if (!ref.empty()) out.push_back(paragraph("• " + ref));
    } else if (type == "statblock" && !jsonText(e, "name").empty()) {
        // A spell, monster or item printed in a book: a link to it (the book reader shows its card).
        const std::string tag = jsonText(e, "tag", jsonText(e, "prop", "creature"));
        EntryNode n = paragraph("{@" + tag + " " + jsonText(e, "name") + "|" + jsonText(e, "source") + "}");
        n.meta = R"({"statblock":true})";
        out.push_back(std::move(n));
    } else if (type == "image" || type == "gallery" || type == "hr" || type == "flowchart") {
        // not shown
    } else {
        EntryNode n;
        n.kind = EntryNode::Kind::Section;
        n.name = jsonText(e, "name");
        parseChildren(e, n);
        if (n.name.empty())
            for (auto& c : n.children) out.push_back(std::move(c));
        else if (!n.children.empty())
            out.push_back(std::move(n));
    }
}

std::vector<EntryNode> nodesOf(const json& e) {
    std::vector<EntryNode> out;
    parseInto(e, out);
    return out;
}

std::optional<json> readJson(const std::string& path, std::vector<std::string>& warnings) {
    const auto text = readTextFile(path);
    if (!text) return std::nullopt;
    json j = json::parse(*text, nullptr, false);
    if (j.is_discarded()) {
        warnings.push_back(path + ": not valid JSON");
        return std::nullopt;
    }
    return j;
}

bool isReprinted(const json& j) {
    return j.contains("reprintedAs") && j["reprintedAs"].is_array() && !j["reprintedAs"].empty();
}

// The 5etools fields the character builder reads, kept as JSON on species, backgrounds, feats and classes.
std::string rawOf(const json& j) {
    static const char* keys[] = {"ability",
                                 "size",
                                 "speed",
                                 "darkvision",
                                 "resist",
                                 "creatureTypes",
                                 "skillProficiencies",
                                 "languageProficiencies",
                                 "toolProficiencies",
                                 "weaponProficiencies",
                                 "armorProficiencies",
                                 "skillToolLanguageProficiencies",
                                 "expertise",
                                 "feats",
                                 "additionalSpells",
                                 "startingProficiencies",
                                 "startingEquipment",
                                 "hd",
                                 "proficiency",
                                 "spellcastingAbility",
                                 "casterProgression",
                                 "optionalfeatureProgression",
                                 "featProgression",
                                 "primaryAbility",
                                 "category",
                                 "prerequisite",
                                 "repeatable",
                                 "lineage"};
    json out = json::object();
    for (const char* k : keys)
        if (j.contains(k)) out[k] = j[k];
    return out.empty() ? std::string() : out.dump();
}

RefEntry baseEntry(RefKind kind, const json& j) {
    RefEntry r;
    r.kind = kind;
    r.name = jsonText(j, "name");
    r.source = jsonText(j, "source");
    r.page = jsonInt(j, "page");
    r.reprinted = isReprinted(j);
    r.editionField = jsonText(j, "edition");
    if (j.contains("entries")) r.body = nodesOf(j["entries"]);
    if (kind == RefKind::Race || kind == RefKind::Background || kind == RefKind::Feat || kind == RefKind::Class)
        r.raw = rawOf(j);
    return r;
}

// ---- Spells -------------------------------------------------------------------------------

std::string schoolName(const std::string& code) {
    static const std::map<std::string, std::string> names = {
        {"A", "Abjuration"}, {"C", "Conjuration"}, {"D", "Divination"}, {"E", "Enchantment"},
        {"V", "Evocation"},  {"I", "Illusion"},    {"N", "Necromancy"}, {"T", "Transmutation"}};
    const auto it = names.find(code);
    return it == names.end() ? code : it->second;
}

std::string timeText(const json& t) {
    if (!t.is_array() || t.empty()) return "";
    std::vector<std::string> parts;
    for (const auto& x : t) {
        const int n = jsonInt(x, "number", 1);
        std::string unit = jsonText(x, "unit");
        if (unit == "bonus") unit = "bonus action";
        std::string part = std::to_string(n) + " " + unit + (n != 1 ? "s" : "");
        if (x.contains("condition")) part += ", " + jsonText(x, "condition");
        parts.push_back(part);
    }
    return join(parts, " or ");
}

std::string rangeText(const json& r) {
    const std::string type = jsonText(r, "type");
    const json d = r.value("distance", json::object());
    const std::string dtype = jsonText(d, "type");
    const int amount = jsonInt(d, "amount");
    auto dist = [&]() {
        if (dtype == "self" || dtype == "touch" || dtype == "sight" || dtype == "unlimited") return capitalize(dtype);
        return std::to_string(amount) + " " + (amount == 1 && dtype == "feet" ? std::string("foot") : dtype);
    };
    if (type == "point") return dist();
    if (type == "special") return "Special";
    if (type == "radius" || type == "sphere" || type == "cone" || type == "line" || type == "cube" ||
        type == "hemisphere" || type == "emanation" || type == "cylinder")
        return "Self (" + std::to_string(amount) + "-" + (dtype == "feet" ? "foot" : dtype) + " " + type + ")";
    return capitalize(type);
}

std::string componentsText(const json& c) {
    std::vector<std::string> parts;
    if (c.value("v", false)) parts.emplace_back("V");
    if (c.value("s", false)) parts.emplace_back("S");
    if (c.contains("m")) {
        const json& m = c["m"];
        parts.push_back("M (" +
                        (m.is_string()   ? m.get<std::string>()
                         : m.is_object() ? jsonText(m, "text")
                                         : "") +
                        ")");
    }
    if (c.value("r", false)) parts.emplace_back("R");
    return join(parts);
}

std::string durationText(const json& d) {
    if (!d.is_array() || d.empty()) return "";
    std::vector<std::string> parts;
    for (const auto& x : d) {
        const std::string type = jsonText(x, "type");
        if (type == "instant")
            parts.emplace_back("Instantaneous");
        else if (type == "permanent")
            parts.emplace_back("Until dispelled");
        else if (type == "special")
            parts.emplace_back("Special");
        else if (type == "timed") {
            const json t = x.value("duration", json::object());
            const int amount = jsonInt(t, "amount", 1);
            std::string text = std::to_string(amount) + " " + jsonText(t, "type") + (amount != 1 ? "s" : "");
            if (x.value("concentration", false)) text.insert(0, "Concentration, up to ");
            parts.push_back(text);
        }
    }
    return join(parts, " or ");
}

void addSpells(ReferenceData& data, const json& file, std::map<std::string, std::set<std::string>>& classes) {
    for (const auto& s : file.value("spell", json::array())) {
        RefEntry r = baseEntry(RefKind::Spell, s);
        const int level = jsonInt(s, "level");
        const std::string school = schoolName(jsonText(s, "school"));
        r.subtitle = level == 0 ? school + " cantrip" : ordinal(level) + "-level " + toLower(school);
        const bool ritual = s.contains("meta") && s["meta"].is_object() && s["meta"].value("ritual", false);
        if (ritual) r.subtitle += " (ritual)";
        r.facts.emplace_back("Casting Time", timeText(s.value("time", json::array())));
        if (s.contains("range")) r.facts.emplace_back("Range", rangeText(s["range"]));
        if (s.contains("components")) r.facts.emplace_back("Components", componentsText(s["components"]));
        r.facts.emplace_back("Duration", durationText(s.value("duration", json::array())));
        std::set<std::string> cls = classes[toLower(r.name + "|" + r.source)];
        // Homebrew spells may list their classes themselves.
        if (s.contains("classes") && s["classes"].is_object())
            for (const auto& c : s["classes"].value("fromClassList", json::array())) cls.insert(jsonText(c, "name"));
        const std::string classList = join(std::vector<std::string>(cls.begin(), cls.end()));
        if (!classList.empty()) r.facts.emplace_back("Classes", classList);
        if (s.contains("entriesHigherLevel")) {
            auto more = nodesOf(s["entriesHigherLevel"]);
            for (auto& n : more) r.body.push_back(std::move(n));
        }
        r.filters["level"] = level == 0 ? "Cantrip" : std::to_string(level);
        r.filters["school"] = school;
        r.filters["class"] = classList;
        if (ritual) r.filters["ritual"] = "Yes";
        // Facets for the filter panel (lists are joined with ", ").
        std::vector<std::string> comps;
        if (s.contains("components") && s["components"].is_object()) {
            const json& c = s["components"];
            if (c.value("v", false)) comps.emplace_back("Verbal");
            if (c.value("s", false)) comps.emplace_back("Somatic");
            if (c.contains("m")) comps.emplace_back("Material");
            if (c.value("r", false)) comps.emplace_back("Royalty");
        }
        r.filters["components"] = join(comps);
        const auto words = [&s](const char* key) {
            std::vector<std::string> out;
            for (const auto& v : s.value(key, json::array()))
                if (v.is_string()) out.push_back(capitalize(v.get<std::string>()));
            return join(out);
        };
        r.filters["damage"] = words("damageInflict");
        r.filters["conditions"] = words("conditionInflict");
        bool concentration = false;
        for (const auto& d : s.value("duration", json::array()))
            if (d.is_object() && d.value("concentration", false)) concentration = true;
        r.filters["concentration"] = concentration ? "Yes" : "No";
        if (!ritual) r.filters["ritual"] = "No";
        data.entries.push_back(std::move(r));
    }
}

void loadSpells(ReferenceData& data, const std::string& dir) {
    auto index = readJson(dir + "/spells/index.json", data.warnings);
    if (!index || !index->is_object()) return;
    // Classes per spell from sources.json: {SRC: {Spell: {"class": [{name, source}]}}}
    std::map<std::string, std::set<std::string>> classes;
    if (const auto sources = readJson(dir + "/spells/sources.json", data.warnings); sources && sources->is_object())
        for (auto src = sources->begin(); src != sources->end(); ++src)
            for (auto sp = src.value().begin(); sp != src.value().end(); ++sp)
                for (const auto& c : sp.value().value("class", json::array()))
                    classes[toLower(sp.key() + "|" + src.key())].insert(jsonText(c, "name"));
    for (auto it = index->begin(); it != index->end(); ++it) {
        if (!it.value().is_string()) continue;
        const auto file = readJson(dir + "/spells/" + it.value().get<std::string>(), data.warnings);
        if (!file) continue;
        addSpells(data, *file, classes);
    }
}
// ---- Items --------------------------------------------------------------------------------

std::string itemTypeText(const std::string& code, const json& i) {
    static const std::map<std::string, std::string> names = {{"M", "Melee weapon"},
                                                             {"R", "Ranged weapon"},
                                                             {"A", "Ammunition"},
                                                             {"LA", "Light armor"},
                                                             {"MA", "Medium armor"},
                                                             {"HA", "Heavy armor"},
                                                             {"S", "Shield"},
                                                             {"P", "Potion"},
                                                             {"SC", "Scroll"},
                                                             {"RG", "Ring"},
                                                             {"WD", "Wand"},
                                                             {"RD", "Rod"},
                                                             {"G", "Adventuring gear"},
                                                             {"AT", "Artisan's tools"},
                                                             {"T", "Tool"},
                                                             {"INS", "Instrument"},
                                                             {"GS", "Gaming set"},
                                                             {"MNT", "Mount"},
                                                             {"TAH", "Tack and harness"},
                                                             {"VEH", "Vehicle"},
                                                             {"FD", "Food and drink"},
                                                             {"TG", "Trade good"},
                                                             {"SCF", "Spellcasting focus"},
                                                             {"OTH", "Other"},
                                                             {"EXP", "Explosive"},
                                                             {"AF", "Ammunition"},
                                                             {"SHP", "Ship"},
                                                             {"AIR", "Airship"}};
    if (i.value("wondrous", false)) return "Wondrous item";
    if (i.value("staff", false)) return "Staff";
    std::string c = code;
    if (!c.empty() && c[0] == '$') return "Treasure";
    const auto it = names.find(c);
    return it == names.end() ? (c.empty() ? "Item" : c) : it->second;
}

void addItems(ReferenceData& data, const json& j, const char* key) {
    {
        for (const auto& i : j.value(key, json::array())) {
            RefEntry r = baseEntry(RefKind::Item, i);
            const std::string type = itemTypeText(jsonText(i, "type").substr(0, jsonText(i, "type").find('|')), i);
            const std::string rarity = jsonText(i, "rarity", "none");
            std::string attune;
            if (i.contains("reqAttune"))
                attune = i["reqAttune"].is_string() ? "requires attunement " + i["reqAttune"].get<std::string>()
                         : i["reqAttune"].is_boolean() && i["reqAttune"].get<bool>() ? "requires attunement"
                                                                                     : "";
            if (rarity == "none") { // mundane gear: the fields the character builder's equipment step needs
                json raw = json::object();
                for (const char* k : {"type", "weight", "value", "dmg1", "dmg2", "dmgType", "ac", "property", "range",
                                      "weaponCategory", "packContents", "strength", "stealth"})
                    if (i.contains(k)) raw[k] = i[k];
                r.raw = raw.dump();
            } else { // magic items: the always-on bonuses an equipped one gives (core itemEffect)
                json raw = json::object();
                for (const char* k :
                     {"type", "bonusAc", "bonusSavingThrow", "bonusAbilityCheck", "ability", "reqAttune", "resist"})
                    if (i.contains(k)) raw[k] = i[k];
                if (!raw.empty()) r.raw = raw.dump();
            }
            r.subtitle = type;
            if (rarity != "none") r.subtitle += ", " + rarity;
            if (!attune.empty()) r.subtitle += " (" + attune + ")";
            if (const int value = jsonInt(i, "value"); value > 0)
                r.facts.emplace_back("Value", value >= 100 ? std::to_string(value / 100) + " gp"
                                                           : std::to_string(value) + " cp");
            if (i.contains("weight")) r.facts.emplace_back("Weight", i["weight"].dump() + " lb.");
            if (i.contains("dmg1"))
                r.facts.emplace_back("Damage",
                                     jsonText(i, "dmg1") +
                                         (i.contains("dmg2") ? " (" + jsonText(i, "dmg2") + " versatile)" : ""));
            if (i.contains("ac")) r.facts.emplace_back("Armor Class", std::to_string(jsonInt(i, "ac")));
            r.filters["rarity"] = rarity;
            r.filters["type"] = type;
            r.filters["attunement"] = attune.empty() ? "No attunement" : "Requires attunement";
            data.entries.push_back(std::move(r));
        }
    }
}

// ---- Rules, conditions, character options ------------------------------------------------

void loadItems(ReferenceData& data, const std::string& dir) {
    if (const auto j = readJson(dir + "/items.json", data.warnings)) addItems(data, *j, "item");
    if (const auto j = readJson(dir + "/items-base.json", data.warnings)) {
        addItems(data, *j, "baseitem");
        data.baseItemsJson = j->dump();
    }
}

void addSimple(ReferenceData& data, const json& j, const char* key, RefKind kind) {
    for (const auto& e : j.value(key, json::array())) {
        RefEntry r = baseEntry(kind, e);
        if (kind == RefKind::Action && e.contains("time") && e["time"].is_array()) {
            std::vector<std::string> times;
            for (const auto& t : e["time"])
                times.push_back(t.is_string() ? t.get<std::string>()
                                              : std::to_string(jsonInt(t, "number", 1)) + " " + jsonText(t, "unit"));
            r.facts.emplace_back("Time", join(times, " or "));
        }
        if (kind == RefKind::Rule) {
            static const std::map<std::string, std::string> types = {
                {"C", "Core rule"}, {"O", "Optional rule"}, {"V", "Variant rule"}, {"VO", "Variant optional rule"}};
            const auto it = types.find(jsonText(e, "ruleType"));
            r.subtitle = it == types.end() ? "Rule" : it->second;
            r.filters["type"] = r.subtitle;
        }
        if (kind == RefKind::Feat) {
            static const std::map<std::string, std::string> categories = {
                {"G", "General"}, {"O", "Origin"}, {"FS", "Fighting Style"}, {"EB", "Epic Boon"}, {"D", "Dragonmark"}};
            const std::string c = jsonText(e, "category");
            const auto it = categories.find(c.substr(0, c.find(':')));
            r.subtitle = (it == categories.end() ? std::string("Feat") : it->second + " feat");
            r.filters["category"] = it == categories.end() ? "Other" : it->second;
            if (e.contains("prerequisite") && e["prerequisite"].is_array() && !e["prerequisite"].empty()) {
                std::vector<std::string> pre;
                const json& p = e["prerequisite"][0];
                if (p.contains("level"))
                    pre.push_back("Level " +
                                  (p["level"].is_number() ? p["level"].dump() : jsonText(p["level"], "level")));
                if (p.contains("ability") && p["ability"].is_array()) {
                    // [{"str": 13}, {"con": 13}] is "Strength or Constitution 13+".
                    std::vector<std::string> names;
                    std::string score;
                    for (const auto& a : p["ability"])
                        for (auto it2 = a.begin(); it2 != a.end(); ++it2) {
                            if (!score.empty() && score != it2.value().dump()) {
                                pre.push_back(join(names, " or ") + " " + score + "+");
                                names.clear();
                            }
                            names.push_back(abilityName(it2.key()));
                            score = it2.value().dump();
                        }
                    if (!names.empty()) pre.push_back(join(names, " or ") + " " + score + "+");
                }
                if (p.contains("spellcasting") || p.contains("spellcasting2020")) pre.emplace_back("Spellcasting");
                // Names from a list of strings ("alert|xphb") or objects with a name.
                const auto names = [&p](const char* key, const char* fallback) {
                    std::vector<std::string> out;
                    for (const auto& x : p.value(key, json::array())) {
                        std::string n = x.is_string() ? x.get<std::string>() : x.is_object() ? jsonText(x, "name") : "";
                        n = n.substr(0, n.find('|'));
                        if (!n.empty()) out.push_back(capitalize(n));
                    }
                    return out.empty() ? std::string(fallback) : join(out, " or ");
                };
                if (p.contains("race")) pre.push_back(names("race", "specific ancestry"));
                if (p.contains("feat")) pre.push_back(names("feat", "another feat") + " feat");
                if (p.contains("other") && p["other"].is_string()) pre.push_back(p["other"].get<std::string>());
                if (!pre.empty()) r.facts.emplace_back("Prerequisite", join(pre));
                r.filters["pre"] = p.dump(); // the raw prerequisite (level up checks who qualifies)
                std::vector<std::string> kinds;
                if (p.contains("level")) kinds.emplace_back("Level");
                if (p.contains("ability")) kinds.emplace_back("Ability score");
                if (p.contains("spellcasting") || p.contains("spellcasting2020")) kinds.emplace_back("Spellcasting");
                if (p.contains("race")) kinds.emplace_back("Ancestry");
                if (p.contains("feat")) kinds.emplace_back("Feat");
                if (p.contains("proficiency")) kinds.emplace_back("Proficiency");
                if (p.contains("background")) kinds.emplace_back("Background");
                if (p.contains("other") || p.contains("otherSummary")) kinds.emplace_back("Other");
                if (kinds.empty()) kinds.emplace_back("Other");
                r.filters["prereq"] = join(kinds);
            }
            if (e.contains("ability") && e["ability"].is_array()) {
                r.filters["ability"] = e["ability"].dump();
                // {"str": 1} -> "+1 Strength"; {"choose": {"from": [...], "amount": 1}} -> "+1 Strength or Dexterity".
                std::vector<std::string> parts;
                const json a = e["ability"].empty() ? json() : e["ability"][0];
                if (a.is_object()) {
                    for (auto it2 = a.begin(); it2 != a.end(); ++it2)
                        if (it2.value().is_number() && it2.key() != "max")
                            parts.push_back("+" + it2.value().dump() + " " + abilityName(it2.key()));
                    const json choose = a.value("choose", json::object());
                    if (choose.is_object() && choose.contains("from") && choose["from"].is_array()) {
                        std::vector<std::string> from;
                        for (const auto& k : choose["from"])
                            if (k.is_string()) from.push_back(abilityName(k.get<std::string>()));
                        if (!from.empty())
                            parts.push_back("+" + std::to_string(jsonInt(choose, "amount", 1)) + " " +
                                            join(from, " or "));
                    }
                    if (!parts.empty() && a.contains("max")) parts.back() += " (up to " + a["max"].dump() + ")";
                }
                if (!parts.empty()) r.facts.emplace_back("Ability Score Increase", join(parts));
            }
            if (e.value("repeatable", false)) r.filters["repeatable"] = "1";
            if (!r.filters.count("prereq") || r.filters["prereq"].empty()) r.filters["prereq"] = "None";
            // Ability score increases offered (fixed or a choice).
            std::set<std::string> abilities;
            for (const auto& a : e.value("ability", json::array())) {
                if (!a.is_object()) continue;
                for (auto it2 = a.begin(); it2 != a.end(); ++it2)
                    if (it2.value().is_number() && it2.key() != "max") abilities.insert(abilityName(it2.key()));
                const json choose = a.value("choose", json::object());
                if (choose.is_object())
                    for (const auto& k : choose.value("from", json::array()))
                        if (k.is_string()) abilities.insert(abilityName(k.get<std::string>()));
            }
            r.filters["abilityBonus"] = join(std::vector<std::string>(abilities.begin(), abilities.end()));
            // What else it gives.
            static const std::pair<const char*, const char*> benefits[] = {
                {"skillProficiencies", "Skill proficiency"},
                {"toolProficiencies", "Tool proficiency"},
                {"languageProficiencies", "Language"},
                {"weaponProficiencies", "Weapon proficiency"},
                {"armorProficiencies", "Armor proficiency"},
                {"savingThrowProficiencies", "Saving throw"},
                {"expertise", "Expertise"},
                {"additionalSpells", "Spells"},
                {"resist", "Damage resistance"},
                {"senses", "Senses"},
                {"skillToolLanguageProficiencies", "Skill or tool proficiency"}};
            std::vector<std::string> gives;
            for (const auto& [key, label] : benefits)
                if (e.contains(key)) gives.emplace_back(label);
            r.filters["benefits"] = join(gives);
        }
        if (kind == RefKind::Background) {
            // 2024: "Ability Scores: Constitution, Wisdom, Charisma" (from the weighted choice).
            for (const auto& a : e.value("ability", json::array()))
                if (a.is_object() && a.contains("choose") && a["choose"].is_object() &&
                    a["choose"].contains("weighted")) {
                    std::vector<std::string> from;
                    for (const auto& k : a["choose"]["weighted"].value("from", json::array()))
                        if (k.is_string()) from.push_back(abilityName(k.get<std::string>()));
                    if (!from.empty()) r.facts.emplace_back("Ability Scores", join(from));
                    break;
                }
            std::vector<std::string> feats;
            for (const auto& f : e.value("feats", json::array()))
                if (f.is_object())
                    for (auto it = f.begin(); it != f.end(); ++it)
                        feats.push_back(capitalize(it.key().substr(0, it.key().find('|'))));
            if (!feats.empty()) r.facts.emplace_back("Feat", join(feats));
            const std::string skills = flagNames(e.value("skillProficiencies", json::array()), "skill");
            if (!skills.empty()) r.facts.emplace_back("Skills", skills);
            const std::string tools = flagNames(e.value("toolProficiencies", json::array()), "tool");
            if (!tools.empty()) r.facts.emplace_back("Tools", tools);
            const std::string languages = flagNames(e.value("languageProficiencies", json::array()), "language");
            if (!languages.empty()) r.facts.emplace_back("Languages", languages);
        }
        if (!r.name.empty()) data.entries.push_back(std::move(r));
    }
}

std::string sizeName(const std::string& code) {
    static const std::map<std::string, std::string> names = {{"T", "Tiny"},  {"S", "Small"}, {"M", "Medium"},
                                                             {"L", "Large"}, {"H", "Huge"},  {"G", "Gargantuan"}};
    const auto it = names.find(code);
    return it == names.end() ? code : it->second;
}

void raceFacts(RefEntry& r, const json& e) {
    if (e.contains("size") && e["size"].is_array()) {
        std::vector<std::string> sizes;
        for (const auto& s : e["size"]) sizes.push_back(sizeName(s.is_string() ? s.get<std::string>() : ""));
        r.facts.emplace_back("Size", join(sizes, " or "));
    }
    if (e.contains("speed")) {
        const json& s = e["speed"];
        std::string speed = s.is_number() ? s.dump() + " ft." : std::to_string(jsonInt(s, "walk", 30)) + " ft.";
        if (s.is_object())
            for (const char* other : {"fly", "swim", "climb"})
                if (s.contains(other) && s[other].is_number())
                    speed += std::string(", ") + other + " " + s[other].dump() + " ft.";
        r.facts.emplace_back("Speed", speed);
    }
    if (e.contains("creatureTypes") && e["creatureTypes"].is_array()) {
        std::vector<std::string> types;
        for (const auto& c : e["creatureTypes"])
            if (c.is_string()) types.push_back(capitalize(c.get<std::string>()));
        if (!types.empty()) r.facts.emplace_back("Creature Type", join(types, " or "));
    }
    if (e.contains("darkvision") && e["darkvision"].is_number())
        r.facts.emplace_back("Darkvision", e["darkvision"].dump() + " ft.");
    const std::string languages = flagNames(e.value("languageProficiencies", json::array()), "language");
    if (!languages.empty()) r.facts.emplace_back("Languages", languages);
    if (e.contains("resist") && e["resist"].is_array()) {
        std::vector<std::string> resist;
        for (const auto& x : e["resist"])
            if (x.is_string()) resist.push_back(capitalize(x.get<std::string>()));
        if (!resist.empty()) r.facts.emplace_back("Resistances", join(resist));
    }
    if (e.contains("ability") && e["ability"].is_array() && !e["ability"].empty()) {
        std::vector<std::string> parts;
        for (auto it = e["ability"][0].begin(); it != e["ability"][0].end(); ++it)
            if (it.value().is_number()) parts.push_back(abilityName(it.key()) + " +" + it.value().dump());
        if (!parts.empty()) r.facts.emplace_back("Ability Scores", join(parts));
    }
}

void loadSimple(ReferenceData& data, const std::string& path, const char* key, RefKind kind) {
    if (const auto j = readJson(path, data.warnings)) addSimple(data, *j, key, kind);
}

void addRaces(ReferenceData& data, const json& j) {
    std::map<std::string, const json*> byKey;
    const json races = j.value("race", json::array()); // kept: byKey points into it
    for (const auto& e : races) {
        RefEntry r = baseEntry(RefKind::Race, e);
        raceFacts(r, e);
        r.subtitle = "Ancestry";
        byKey[toLower(r.key())] = &e;
        if (!r.name.empty()) data.entries.push_back(std::move(r));
    }
    for (const auto& s : j.value("subrace", json::array())) {
        const std::string sub = jsonText(s, "name");
        if (sub.empty()) continue;
        const auto parent = byKey.find(toLower(jsonText(s, "raceName") + "|" + jsonText(s, "raceSource")));
        RefEntry r = baseEntry(RefKind::Race, s);
        r.name = jsonText(s, "raceName") + " (" + sub + ")";
        r.subtitle = "Subrace of " + jsonText(s, "raceName");
        if (parent != byKey.end()) {
            json raw = r.raw.empty() ? json::object() : json::parse(r.raw);
            const std::string parentRaw = rawOf(*parent->second);
            raw["_parent"] = parentRaw.empty() ? json::object() : json::parse(parentRaw);
            raw["_parentSource"] = jsonText(s, "raceSource");
            r.raw = raw.dump();
            raceFacts(r, *parent->second);
            auto base =
                parent->second->contains("entries") ? nodesOf((*parent->second)["entries"]) : std::vector<EntryNode>{};
            base.insert(base.end(), r.body.begin(), r.body.end());
            r.body = std::move(base);
        }
        raceFacts(r, s);
        data.entries.push_back(std::move(r));
    }
}

void loadRaces(ReferenceData& data, const std::string& dir) {
    if (const auto j = readJson(dir + "/races.json", data.warnings)) addRaces(data, *j);
}

// "Uses: 2 (3 at level 6); regained on a long rest." for a workshop feature's limited uses.
std::string resourceText(const json& r) {
    const json uses = r.value("uses", json());
    std::string out;
    if (uses.is_string() && uses == "pb")
        out = "your proficiency bonus";
    else if (uses.is_string())
        out = "your " + abilityName(uses.get<std::string>()) + " modifier (minimum of 1)";
    else if (uses.is_number_integer())
        out = uses.dump();
    else if (uses.is_object()) {
        std::vector<std::pair<int, int>> steps;
        for (auto it = uses.begin(); it != uses.end(); ++it)
            if (it.value().is_number_integer()) steps.emplace_back(std::atoi(it.key().c_str()), it.value().get<int>());
        std::sort(steps.begin(), steps.end());
        for (std::size_t i = 0; i < steps.size(); ++i)
            out += i == 0 ? std::to_string(steps[i].second)
                          : (i == 1 ? " (" : ", ") + std::to_string(steps[i].second) + " at level " +
                                std::to_string(steps[i].first);
        if (steps.size() > 1) out += ")";
    }
    if (out.empty()) return "";
    const std::string name = jsonText(r, "name");
    return "{@b " + (name.empty() ? std::string("Uses") : name) + ":} " + out + "; you regain all of them on a " +
           (jsonText(r, "rest") == "short" ? "short or long rest." : "long rest.");
}

// A class or subclass feature as a "Level 3: Name" section (with its limited uses, if any).
EntryNode featureNode(const json& f) {
    EntryNode n;
    n.kind = EntryNode::Kind::Section;
    n.name = "Level " + std::to_string(jsonInt(f, "level")) + ": " + jsonText(f, "name");
    if (f.contains("entries")) n.children = nodesOf(f["entries"]);
    if (f.value("isClassFeatureVariant", false)) n.meta = json{{"optional", true}}.dump(); // Tasha's optional features
    if (f.contains("dndToolboxResource") && f["dndToolboxResource"].is_object()) {
        const std::string text = resourceText(f["dndToolboxResource"]);
        if (!text.empty()) {
            EntryNode p;
            p.text = text;
            n.children.push_back(std::move(p));
            json meta = n.meta.empty() ? json::object() : json::parse(n.meta);
            meta["resource"] = f["dndToolboxResource"];
            n.meta = meta.dump();
        }
    }
    return n;
}

void addClasses(ReferenceData& data, const json& file, bool orphanSubclasses) {
    const json features = file.value("classFeature", json::array());
    const json subFeatures = file.value("subclassFeature", json::array());
    for (const auto& c : file.value("class", json::array())) {
        RefEntry r = baseEntry(RefKind::Class, c);
        r.body.clear();
        const json hd = c.value("hd", json::object());
        if (!hd.empty()) r.facts.emplace_back("Hit Die", "d" + std::to_string(jsonInt(hd, "faces", 8)));
        std::vector<std::string> saves;
        for (const auto& p : c.value("proficiency", json::array()))
            if (p.is_string()) saves.push_back(abilityName(p.get<std::string>()));
        if (!saves.empty()) r.facts.emplace_back("Saving Throws", join(saves));
        const json start = c.value("startingProficiencies", json::object());
        std::vector<std::string> armor, weapons;
        for (const auto& a : start.value("armor", json::array())) armor.push_back(inlineText(a));
        for (const auto& w : start.value("weapons", json::array())) weapons.push_back(inlineText(w));
        if (!armor.empty()) r.facts.emplace_back("Armor", join(armor));
        if (!weapons.empty()) r.facts.emplace_back("Weapons", join(weapons));
        // Prepared spells: a formula (2014: "<$level$> + <$wis_mod$>") or a number per level (2024).
        const std::string formula = jsonText(c, "preparedSpells");
        if (!formula.empty()) {
            const bool half = formula.find("/ 2") != std::string::npos;
            std::string ability;
            for (const char* a : {"str", "dex", "con", "int", "wis", "cha"})
                if (formula.find(std::string("<$") + a + "_mod$>") != std::string::npos) ability = abilityName(a);
            if (!ability.empty())
                r.facts.emplace_back("Prepared Spells", std::string(half ? "Half your level" : "Your level") + " + " +
                                                            ability + " modifier");
        } else if (c.contains("preparedSpellsProgression") && c["preparedSpellsProgression"].is_array()) {
            std::string list;
            for (const auto& n : c["preparedSpellsProgression"])
                if (n.is_number_integer()) list += (list.empty() ? "" : ", ") + std::to_string(n.get<int>());
            if (!list.empty()) r.facts.emplace_back("Prepared Spells", list + " (by level)");
        }
        // For level up (hidden filters): spell counts by level and the class table's number columns
        // ("Rages", "Ki Points"), as "2,2,3,...".
        const auto numbers = [](const json& list) {
            std::string out;
            for (const auto& n : list) out += (out.empty() ? "" : ",") + (n.is_number_integer() ? n.dump() : "0");
            return out;
        };
        if (c.contains("cantripProgression") && c["cantripProgression"].is_array())
            r.filters["progression:cantrips"] = numbers(c["cantripProgression"]);
        if (c.contains("spellsKnownProgression") && c["spellsKnownProgression"].is_array())
            r.filters["progression:known"] = numbers(c["spellsKnownProgression"]);
        for (const auto& g : c.value("classTableGroups", json::array())) {
            const json labels = g.value("colLabels", json::array());
            const json rows = g.value("rows", json::array());
            for (std::size_t col = 0; col < labels.size(); ++col) {
                if (!labels[col].is_string()) continue;
                std::string values;
                bool numeric = !rows.empty();
                for (const auto& row : rows) {
                    if (!row.is_array() || col >= row.size()) {
                        numeric = false;
                        break;
                    }
                    const json& cell = row[col];
                    int v = 0;
                    if (cell.is_number_integer())
                        v = cell.get<int>();
                    else if (cell.is_object() && cell.contains("value") && cell["value"].is_number_integer())
                        v = cell["value"].get<int>(); // {"type":"bonus","value":2}
                    else if (cell.is_string()) {
                        const std::string text = stripTags(cell.get<std::string>());
                        if (text == "\u2014" || text == "-" || text == "—" ||
                            text == "Unlimited") // Rages at 20th level
                            v = 0;
                        else if (!text.empty() && std::isdigit(static_cast<unsigned char>(text[0])))
                            v = std::atoi(text.c_str());
                        else
                            numeric = false;
                    } else
                        numeric = false;
                    if (!numeric) break;
                    values += (values.empty() ? "" : ",") + std::to_string(v);
                }
                if (!numeric) continue;
                // "{@filter Invocations Known|optionalfeatures|feature type=ei}": the shown text is the first part.
                std::string label = labels[col].get<std::string>();
                if (label.rfind("{@", 0) == 0 && label.find(' ') != std::string::npos) {
                    const std::size_t start = label.find(' ') + 1;
                    label = label.substr(start, label.find_first_of("|}", start) - start);
                }
                r.filters["table:" + stripTags(label)] = values;
            }
        }
        r.subtitle = "Class";
        if (c.contains("casterProgression") && c["casterProgression"].is_string())
            r.filters["caster"] = c["casterProgression"].get<std::string>();
        // Features by level.
        std::vector<const json*> own;
        for (const auto& f : features)
            if (jsonText(f, "className") == r.name && jsonText(f, "classSource") == r.source) own.push_back(&f);
        std::stable_sort(own.begin(), own.end(),
                         [](const json* a, const json* b) { return jsonInt(*a, "level") < jsonInt(*b, "level"); });
        for (const json* f : own) r.body.push_back(featureNode(*f));
        // Subclasses, folded.
        for (const auto& s : file.value("subclass", json::array())) {
            if (jsonText(s, "className") != r.name || jsonText(s, "classSource") != r.source) continue;
            EntryNode sub;
            sub.kind = EntryNode::Kind::Section;
            sub.collapsible = true;
            sub.name = jsonText(s, "name") + " (" + jsonText(s, "source") + ")";
            sub.edition = editionOf(jsonText(s, "edition"), jsonText(s, "source"));
            std::vector<const json*> sf;
            for (const auto& f : subFeatures)
                if (jsonText(f, "className") == r.name &&
                    jsonText(f, "subclassShortName") == jsonText(s, "shortName") &&
                    jsonText(f, "subclassSource") == jsonText(s, "source"))
                    sf.push_back(&f);
            std::stable_sort(sf.begin(), sf.end(),
                             [](const json* a, const json* b) { return jsonInt(*a, "level") < jsonInt(*b, "level"); });
            for (const json* f : sf) sub.children.push_back(featureNode(*f));
            json meta = json::object();
            if (s.contains("casterProgression") && s["casterProgression"].is_string())
                meta["caster"] = s["casterProgression"];
            // The subclass's spells (domain, oath, specialist...): always prepared, by class level.
            if (s.contains("additionalSpells") && s["additionalSpells"].is_array()) {
                meta["spells"] = s["additionalSpells"];
                meta["short"] = jsonText(s, "shortName");
                meta["name"] = jsonText(s, "name");
            }
            if (!meta.empty()) sub.meta = meta.dump();
            r.body.push_back(std::move(sub));
        }
        if (!r.name.empty()) data.entries.push_back(std::move(r));
    }
    if (!orphanSubclasses) return;
    for (const auto& s : file.value("subclass", json::array())) {
        bool hasParent = false;
        for (const auto& c : file.value("class", json::array()))
            hasParent = hasParent || (jsonText(c, "name") == jsonText(s, "className") &&
                                      jsonText(c, "source") == jsonText(s, "classSource"));
        if (hasParent) continue;
        RefEntry r = baseEntry(RefKind::Class, s);
        r.body.clear();
        r.name = jsonText(s, "className") + ": " + jsonText(s, "name");
        r.subtitle = "Subclass of " + jsonText(s, "className");
        std::vector<const json*> sf;
        for (const auto& f : subFeatures)
            if (jsonText(f, "subclassShortName") == jsonText(s, "shortName") &&
                jsonText(f, "subclassSource") == jsonText(s, "source"))
                sf.push_back(&f);
        std::stable_sort(sf.begin(), sf.end(),
                         [](const json* a, const json* b) { return jsonInt(*a, "level") < jsonInt(*b, "level"); });
        for (const json* f : sf) r.body.push_back(featureNode(*f));
        r.filters["className"] = jsonText(s, "className");
        if (s.contains("casterProgression") && s["casterProgression"].is_string())
            r.filters["caster"] = s["casterProgression"].get<std::string>();
        if (!jsonText(s, "name").empty()) data.entries.push_back(std::move(r));
    }
}

void loadClasses(ReferenceData& data, const std::string& dir) {
    const auto index = readJson(dir + "/class/index.json", data.warnings);
    if (!index || !index->is_object()) return;
    for (auto it = index->begin(); it != index->end(); ++it) {
        if (!it.value().is_string()) continue;
        const auto file = readJson(dir + "/class/" + it.value().get<std::string>(), data.warnings);
        if (file) addClasses(data, *file, false);
    }
}

void loadQuickReference(ReferenceData& data, const std::string& dir) {
    int order = 0;
    auto addBook = [&](const std::string& path, const char* key, const std::string& prefix) {
        const auto j = readJson(path, data.warnings);
        if (!j) return;
        const json contents =
            j->value("reference", json::object()).value(key, json::object()).value("contents", json::array());
        const json sections = j->value("data", json::object()).value(key, json::array());
        for (std::size_t i = 0; i < sections.size(); ++i) {
            const std::string section =
                prefix + (i < contents.size() ? jsonText(contents[i], "name") : "Section " + std::to_string(i + 1));
            ++order;
            for (const auto& e : sections[i].value("entries", json::array())) {
                if (!e.is_object() || jsonText(e, "name").empty()) continue;
                RefEntry r = baseEntry(RefKind::QuickRef, e);
                if (r.source.empty()) r.source = "PHB";
                r.section = section;
                r.sectionOrder = order;
                r.subtitle = section;
                r.filters["section"] = section;
                data.entries.push_back(std::move(r));
            }
        }
    };
    addBook(dir + "/generated/bookref-quick.json", "bookref-quick", "");
    addBook(dir + "/generated/bookref-dmscreen.json", "bookref-dmscreen", "DM Screen: ");
    // 2024: the rules glossary and actions, copied from the Rules / Actions entries loaded above.
    std::vector<RefEntry> modern;
    for (const auto& e : data.entries) {
        const bool glossary = e.kind == RefKind::Rule && e.source == "XPHB" && e.subtitle == "Core rule";
        const bool action = e.kind == RefKind::Action && e.source == "XPHB";
        if (!glossary && !action) continue;
        RefEntry r = e;
        r.kind = RefKind::QuickRef;
        r.section = glossary ? "2024 Rules Glossary" : "2024 Actions";
        r.sectionOrder = order + (glossary ? 1 : 2);
        r.subtitle = r.section;
        r.filters = {{"section", r.section}};
        modern.push_back(std::move(r));
    }
    for (auto& r : modern) data.entries.push_back(std::move(r));
}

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

std::vector<EntryNode> parseEntryNodes(const std::string& entriesJson) {
    const json j = json::parse(entriesJson, nullptr, false);
    return j.is_discarded() ? std::vector<EntryNode>{} : nodesOf(j);
}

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

void addMonsters(ReferenceData& data, const std::vector<Monster>& monsters) {
    std::vector<RefEntry> added;
    added.reserve(monsters.size());
    for (const auto& m : monsters) {
        RefEntry r;
        r.kind = RefKind::Monster;
        r.name = m.name;
        r.source = m.source;
        r.reprinted = !m.reprintedAs.empty();
        r.editionField = m.edition;
        r.subtitle = m.sizeType;
        r.filters["cr"] = m.challenge;
        const std::string type = m.sizeType.substr(m.sizeType.find(' ') + 1);
        r.filters["type"] = type.substr(0, type.find(' '));
        r.filters["size"] = m.sizeType.substr(0, m.sizeType.find(' '));
        std::vector<std::string> places;
        places.reserve(m.environments.size());
        for (const auto& env : m.environments) places.push_back(capitalize(env));
        r.filters["environment"] = join(places);
        added.push_back(std::move(r));
    }
    data.entries.erase(std::remove_if(data.entries.begin(), data.entries.end(),
                                      [](const RefEntry& e) { return e.kind == RefKind::Monster; }),
                       data.entries.end());
    data.entries.insert(data.entries.end(), added.begin(), added.end());
    std::stable_sort(data.entries.begin(), data.entries.end(), [](const RefEntry& a, const RefEntry& b) {
        if (a.kind != b.kind) return a.kind < b.kind;
        const int c = toLower(a.name).compare(toLower(b.name));
        return c != 0 ? c < 0 : a.source < b.source;
    });
}

namespace {
// optionalfeatures (fighting styles, invocations...) as ReferenceData::optionalFeaturesJson items.
void addOptionalFeatures(ReferenceData& data, const json& j) {
    if (!j.contains("optionalfeature") || !j["optionalfeature"].is_array()) return;
    json list = data.optionalFeaturesJson.empty() ? json::array() : json::parse(data.optionalFeaturesJson);
    for (const auto& o : j["optionalfeature"]) {
        if (!o.is_object() || jsonText(o, "name").empty()) continue;
        list.push_back({{"name", jsonText(o, "name")},
                        {"source", jsonText(o, "source")},
                        {"edition", editionOf(jsonText(o, "edition"), jsonText(o, "source"))},
                        {"types", o.value("featureType", json::array())},
                        {"pre", o.value("prerequisite", json())},
                        {"text", o.contains("entries") ? nodesMarkdown(nodesOf(o["entries"])) : std::string()}});
    }
    data.optionalFeaturesJson = list.dump();
}
} // namespace

void addReferenceDocument(ReferenceData& data, const std::string& jsonText) {
    const json j = json::parse(jsonText, nullptr, false);
    if (!j.is_object()) return;
    const std::size_t before = data.entries.size();
    addOptionalFeatures(data, j);
    std::map<std::string, std::set<std::string>> noClasses;
    addSpells(data, j, noClasses);
    addItems(data, j, "item");
    addItems(data, j, "baseitem");
    if (j.contains("magicvariant") && !data.baseItemsJson.empty()) // one item per base item it fits
        addItems(data, json::parse(expandMagicVariants(data.baseItemsJson, jsonText)), "item");
    addSimple(data, j, "condition", RefKind::Condition);
    addSimple(data, j, "disease", RefKind::Disease);
    addSimple(data, j, "status", RefKind::Status);
    addSimple(data, j, "action", RefKind::Action);
    addSimple(data, j, "variantrule", RefKind::Rule);
    addSimple(data, j, "feat", RefKind::Feat);
    addSimple(data, j, "background", RefKind::Background);
    addRaces(data, j);
    addClasses(data, j, true);
    for (std::size_t i = before; i < data.entries.size(); ++i) data.entries[i].homebrew = true;
}

ReferenceData loadReference(const std::string& dir) {
    ReferenceData data;
    loadSpells(data, dir);
    loadItems(data, dir);
    loadSimple(data, dir + "/conditionsdiseases.json", "condition", RefKind::Condition);
    loadSimple(data, dir + "/conditionsdiseases.json", "disease", RefKind::Disease);
    loadSimple(data, dir + "/conditionsdiseases.json", "status", RefKind::Status);
    loadSimple(data, dir + "/actions.json", "action", RefKind::Action);
    loadSimple(data, dir + "/variantrules.json", "variantrule", RefKind::Rule);
    loadSimple(data, dir + "/feats.json", "feat", RefKind::Feat);
    loadSimple(data, dir + "/backgrounds.json", "background", RefKind::Background);
    loadRaces(data, dir);
    loadClasses(data, dir);
    loadQuickReference(data, dir);
    if (const auto j = readJson(dir + "/optionalfeatures.json", data.warnings)) addOptionalFeatures(data, *j);
    std::stable_sort(data.entries.begin(), data.entries.end(), [](const RefEntry& a, const RefEntry& b) {
        if (a.kind != b.kind) return a.kind < b.kind;
        const int c = toLower(a.name).compare(toLower(b.name));
        return c != 0 ? c < 0 : a.source < b.source;
    });
    return data;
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
