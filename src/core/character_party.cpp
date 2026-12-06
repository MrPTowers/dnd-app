// Characters as party members (the campaign's party notes) and the sheet summary kept in the PC note.

#include "core/character.h"

#include "core/campaign.h"
#include "core/note.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <regex>

namespace dnd {

using nlohmann::json;

// ---- Party members --------------------------------------------------------------------------

namespace {
// The class as PC notes write it: "Warlock, The Fathomless" or "Fighter (3), Wizard (2)".
std::string partyClassText(const Character& c) {
    if (c.classes.size() == 1)
        return c.classes[0].name + (c.classes[0].subclass.empty() ? "" : ", " + c.classes[0].subclass);
    std::string out;
    for (const auto& k : c.classes) {
        if (!out.empty()) out += ", ";
        out += k.name + (k.subclass.empty() ? "" : ", " + k.subclass) + " (" + std::to_string(k.level) + ")";
    }
    return out;
}
} // namespace

PartyMember toPartyMember(const Character& c) {
    PartyMember m;
    m.name = c.name;
    m.player = c.player;
    m.className = partyClassText(c);
    m.level = c.level();
    m.armorClass = c.armorClass;
    m.maxHp = c.maxHp;
    m.initiativeModifier = c.initiative();
    m.passivePerception = c.passivePerception();
    m.pcNote = c.pcNote;
    m.slotsMax = c.slotsMax;
    m.slotsUsed = c.slotsUsed;
    m.pactSlots = c.pactSlots;
    m.pactLevel = c.pactLevel;
    m.pactUsed = c.pactUsed;
    for (const auto& r : c.resources) m.resources.push_back({r.name, r.max, r.used, r.shortRest});
    m.spellList = c.spellList;
    m.file = c.file;
    return m;
}

namespace {
int hitDieFor(const std::string& className) {
    std::string n = className;
    for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (n == "barbarian") return 12;
    if (n == "fighter" || n == "paladin" || n == "ranger") return 10;
    if (n == "sorcerer" || n == "wizard") return 6;
    return 8;
}

// "Warlock, The Fathomless (4)" / "Fighter (3), Wizard (2)" / "Wizard" -> classes.
std::vector<CharacterClass> classesFromLine(const std::string& line, int totalLevel) {
    std::vector<CharacterClass> out;
    std::string rest = line;
    // Split on '/' or on "), " between classes.
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= rest.size(); ++i) {
        const bool end = i == rest.size();
        if (end || rest[i] == '/' || (rest[i] == ',' && i > 0 && rest[i - 1] == ')')) {
            parts.push_back(rest.substr(start, i - start));
            start = i + 1;
        }
    }
    for (std::string p : parts) {
        const auto trim = [](const std::string& s) {
            const auto b = s.find_first_not_of(" \t");
            const auto e = s.find_last_not_of(" \t");
            return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
        };
        p = trim(p);
        if (p.empty()) continue;
        CharacterClass k;
        k.level = 0;
        if (const auto open = p.rfind('('); open != std::string::npos && p.back() == ')') {
            const std::string inner = p.substr(open + 1, p.size() - open - 2);
            if (!inner.empty() && std::all_of(inner.begin(), inner.end(), ::isdigit)) {
                k.level = std::stoi(inner);
                p = trim(p.substr(0, open));
            }
        }
        if (const auto comma = p.find(','); comma != std::string::npos) {
            k.subclass = trim(p.substr(comma + 1));
            p = trim(p.substr(0, comma));
        }
        k.name = p;
        k.hitDie = hitDieFor(p);
        out.push_back(k);
    }
    if (out.size() == 1 && out[0].level == 0) out[0].level = totalLevel;
    for (auto& k : out) k.level = std::clamp(k.level, 1, 20);
    return out;
}
} // namespace

void applyPartyMember(Character& c, const PartyMember& m) {
    c.name = m.name;
    c.player = m.player;
    if (m.className != partyClassText(c) || m.level != c.level()) {
        auto classes = classesFromLine(m.className, m.level);
        if (classes.size() == 1) classes[0].level = std::clamp(m.level, 1, 20);
        // Keep hit dice and hit die sizes of classes that are still there.
        for (auto& k : classes)
            for (const auto& old : c.classes)
                if (old.name == k.name) {
                    k.hitDie = old.hitDie;
                    k.hitDiceUsed = std::min(old.hitDiceUsed, k.level);
                    if (k.subclass.empty()) k.subclass = old.subclass;
                }
        c.classes = classes;
    }
    c.armorClass = m.armorClass;
    if (c.hp == c.maxHp || c.hp > m.maxHp) c.hp = m.maxHp; // keep damage taken unless it no longer fits
    c.maxHp = m.maxHp;
    if (m.initiativeModifier != c.initiative()) c.initiativeOverride = m.initiativeModifier;
    if (m.passivePerception != c.passivePerception()) c.passivePerceptionOverride = m.passivePerception;
    c.pcNote = m.pcNote;
    c.slotsMax = m.slotsMax;
    c.slotsUsed = m.slotsUsed;
    c.pactSlots = m.pactSlots;
    c.pactLevel = m.pactLevel;
    c.pactUsed = m.pactUsed;
    c.resources.clear();
    for (const auto& r : m.resources) c.resources.push_back({r.name, r.max, r.used, r.shortRest});
    c.spellList = m.spellList;
}

Character characterFromPartyMember(const PartyMember& m) {
    Character c;
    c.classes.clear();
    applyPartyMember(c, m);
    c.hp = c.maxHp;
    c.initiativeOverride = m.initiativeModifier;
    c.passivePerceptionOverride = m.passivePerception;
    return c;
}

// ---- PC note summary ------------------------------------------------------------------------

namespace {
constexpr const char* kSheetHeading = "## Sheet (DnD Toolbox)";

std::string signedNumber(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

std::string sheetSection(const Character& c) {
    std::string s = std::string(kSheetHeading) + "\n\n";
    s += "*Written by DnD Toolbox from the character sheet; changes here are replaced.*\n\n";
    s += "**" + (c.classLine().empty() ? std::string("Level ") + std::to_string(c.level()) : c.classLine()) + "**";
    if (!c.species.empty()) s += " · " + c.species;
    if (!c.background.empty()) s += " · " + c.background;
    s += "\n\n";
    s += "AC " + std::to_string(c.armorClass) + " · HP " + std::to_string(c.maxHp) + " · Speed " +
         std::to_string(c.speed) + " ft. · Initiative " + signedNumber(c.initiative()) + " · Passive Perception " +
         std::to_string(c.passivePerception()) + " · Proficiency " + signedNumber(c.proficiencyBonus()) + "\n\n";
    s += "| STR | DEX | CON | INT | WIS | CHA |\n| --- | --- | --- | --- | --- | --- |\n|";
    for (std::size_t i = 0; i < 6; ++i)
        s += " " + std::to_string(c.abilities[i]) + " (" + signedNumber(c.modifier(static_cast<Ability>(i))) + ") |";
    s += "\n";
    std::string saves;
    for (std::size_t i = 0; i < 6; ++i)
        if (c.saveProficient[i]) {
            std::string key = kAbilityKeys[i];
            key[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(key[0])));
            saves += (saves.empty() ? "" : ", ") + key + " " + signedNumber(c.saveBonus(static_cast<Ability>(i)));
        }
    if (!saves.empty()) s += "\n**Saves:** " + saves + "\n";
    std::string skills;
    for (const auto& info : characterSkills())
        if (c.skillLevel(info.name) > 0)
            skills +=
                (skills.empty() ? "" : ", ") + std::string(info.name) + " " + signedNumber(c.skillBonus(info.name));
    if (!skills.empty()) s += "\n**Skills:** " + skills + "\n";
    if (!c.attacks.empty()) {
        s += "\n**Attacks:**\n";
        for (const auto& a : c.attacks) {
            s += "- " + a.name;
            if (!a.toHit.empty()) s += ": " + a.toHit;
            if (!a.damage.empty()) s += ", " + a.damage;
            s += "\n";
        }
    }
    return s;
}
} // namespace

std::string newPcNoteText(const std::string& filledTemplate, const Character& c) {
    std::string text = filledTemplate;
    if (text.empty()) text = "---\ntags:\n  - pc\n---\n# " + c.name + "\n";
    // Make sure the note carries the tag the app finds PC notes by.
    if (text.find("\n  - pc\n") == std::string::npos && text.find("tags: pc") == std::string::npos &&
        text.find("[pc") == std::string::npos) {
        if (text.rfind("---\n", 0) == 0 && text.find("\ntags:\n") != std::string::npos)
            text.insert(text.find("\ntags:\n") + 7, "  - pc\n");
        else if (text.rfind("---\n", 0) == 0)
            text.insert(4, "tags:\n  - pc\n");
        else
            text = "---\ntags:\n  - pc\n---\n" + text;
    }
    return pcNoteWithSummary(text, c);
}

std::string pcNoteWithSummary(const std::string& noteText, const Character& c) {
    Note note = Note::parse(noteText);
    note.set("level", c.level());
    if (!c.classLine().empty()) note.set("class", c.classLine());
    note.set("ac", c.armorClass);
    note.set("max-hp", c.maxHp);
    for (std::size_t i = 0; i < 6; ++i) note.set(kAbilityKeys[i], c.abilities[i]);

    std::string body = note.body;
    const std::string section = sheetSection(c);
    const auto at = body.find(kSheetHeading);
    if (at != std::string::npos && (at == 0 || body[at - 1] == '\n')) {
        // Replace up to the next heading of the same or higher level.
        std::size_t end = body.size();
        for (std::size_t pos = body.find('\n', at); pos != std::string::npos; pos = body.find('\n', pos + 1)) {
            if (body.compare(pos + 1, 3, "## ") == 0 || body.compare(pos + 1, 2, "# ") == 0) {
                end = pos + 1;
                break;
            }
        }
        const bool more = end < body.size();
        body = body.substr(0, at) + section + (more ? "\n" : "") + body.substr(end);
    } else {
        while (!body.empty() && (body.back() == '\n' || body.back() == ' ')) body.pop_back();
        body += (body.empty() ? "" : "\n\n") + section;
    }
    note.body = body;
    return note.serialize();
}

} // namespace dnd
