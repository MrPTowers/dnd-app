#include "core/companion.h"

#include "core/text.h"

#include <algorithm>
#include <regex>

namespace dnd {

// Attacks in a monster's actions: to hit, damage with its type, reach or range.
static std::vector<CharacterAttack> monsterAttacks(const Monster& m);

namespace {

std::string withSign(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

int classLevel(const Character& c, const std::string& name) {
    int level = 0;
    for (const auto& k : c.classes)
        if (toLower(k.name) == toLower(name)) level += k.level;
    return level;
}

std::string featureText(const MonsterFeature& f) {
    std::string text;
    for (const auto& p : f.text) text += (text.empty() ? "" : " ") + monsterPlainText(p);
    return monsterPlainText(f.name) + ". " + text;
}

} // namespace

std::vector<CharacterAttack> monsterAttacks(const Monster& m) {
    static const std::regex hit(R"(\{@hit (-?\d+)\})");
    static const std::regex damage(R"(\{@damage ([^}]+)\}\)?\s*([A-Za-z]+) damage)");
    static const std::regex reach(R"((reach|range) ([\d/]+ ft\.))");
    std::vector<CharacterAttack> out;
    for (const auto& f : m.actions) {
        std::string text;
        for (const auto& p : f.text) text += p + " ";
        std::smatch h;
        if (!std::regex_search(text, h, hit)) continue;
        CharacterAttack a;
        a.name = monsterPlainText(f.name);
        a.toHit = withSign(std::stoi(h[1].str()));
        if (std::smatch d; std::regex_search(text, d, damage)) {
            std::string dice = d[1].str();
            dice.erase(std::remove(dice.begin(), dice.end(), ' '), dice.end());
            a.damage = dice + " " + toLower(d[2].str());
        }
        if (std::smatch r; std::regex_search(text, r, reach)) a.range = r[2].str();
        out.push_back(std::move(a));
    }
    return out;
}

Companion companionFromMonster(const Monster& m, const std::string& kind) {
    Companion c;
    c.name = m.name;
    c.kind = kind;
    c.monster = m.key();
    c.armorClass = m.armorClass;
    c.maxHp = c.hp = std::max(1, m.hitPoints);
    c.speed = m.speed;
    c.abilities = m.stats;
    c.attacks = monsterAttacks(m);
    for (const auto& f : m.traits) c.notes += (c.notes.empty() ? "" : "\n") + featureText(f);
    for (const auto& f : m.actions) c.notes += (c.notes.empty() ? "" : "\n") + featureText(f);
    for (const auto& f : m.bonusActions) c.notes += (c.notes.empty() ? "" : "\n") + featureText(f);
    for (const auto& f : m.reactions) c.notes += (c.notes.empty() ? "" : "\n") + featureText(f);
    return c;
}

std::vector<std::string> classCompanionNames() {
    return {"Steel Defender",   "Homunculus Servant", "Beast of the Land",
            "Beast of the Sea", "Beast of the Sky",   "Drake Companion"};
}

std::optional<Companion> classCompanion(const std::string& name, const Character& owner) {
    const int pb = owner.proficiencyBonus(), intMod = owner.modifier(Int), wisMod = owner.modifier(Wis);
    const bool rules2024 = owner.edition == 2024;
    Companion c;
    c.name = name;
    c.scaling = name;
    c.kind = "Companion";
    const auto attack = [&c](const std::string& n, int toHit, const std::string& damage, const std::string& range) {
        c.attacks.push_back({n, withSign(toHit), damage, range, "", ""});
    };
    if (name == "Steel Defender") {
        const int level = std::max(1, classLevel(owner, "Artificer"));
        c.armorClass = 15;
        c.maxHp = 2 + intMod + 5 * level;
        c.speed = "40 ft.";
        c.abilities = {14, 12, 14, 4, 10, 6};
        attack("Force-Empowered Rend", pb + intMod, "1d8" + withSign(pb) + " force", "5 ft.");
        c.notes = "Acts on your initiative, right after you; takes the Dodge action unless you use a bonus action to "
                  "command it. Deflect Attack (reaction): impose disadvantage on an attack against a creature within 5 "
                  "ft. Repair (3/day): restores 2d8 + PB HP to itself or a construct.";
    } else if (name == "Homunculus Servant") {
        const int level = std::max(1, classLevel(owner, "Artificer"));
        c.armorClass = 13;
        c.maxHp = 1 + intMod + level;
        c.speed = "20 ft., fly 30 ft.";
        c.abilities = {4, 15, 12, 10, 10, 7};
        attack("Force Strike", pb + intMod, "1d4" + withSign(pb) + " force", "30 ft.");
        c.notes = "Evasion. Channel Magic (reaction): delivers a spell you cast that has a range of touch.";
    } else if (name == "Beast of the Land" || name == "Beast of the Sea" || name == "Beast of the Sky") {
        const int level = std::max(1, classLevel(owner, "Ranger"));
        const int bonus = rules2024 ? wisMod : pb; // 2024: Wisdom; Tasha's: proficiency bonus
        c.armorClass = 13 + bonus;
        const bool sky = name == "Beast of the Sky";
        c.maxHp = sky ? 4 + 4 * level : 5 + 5 * level;
        if (name == "Beast of the Land") {
            c.speed = "40 ft., climb 40 ft.";
            c.abilities = {14, 14, 15, 8, 14, 11};
            attack(rules2024 ? "Rend" : "Maul", pb + wisMod, "1d8+2" + withSign(bonus) + " slashing", "5 ft.");
            c.notes = "Primal Bond: add your proficiency bonus to its ability checks and saves. Charge: moving 20 ft. "
                      "straight before a hit adds 1d6 damage and can knock a Large or smaller target prone.";
        } else if (name == "Beast of the Sea") {
            c.speed = "5 ft., swim 60 ft.";
            c.abilities = {14, 14, 15, 8, 14, 11};
            attack("Binding Strike", pb + wisMod, "1d6+2" + withSign(bonus) + " piercing", "5 ft.");
            c.notes = "Amphibious. Binding Strike: the target is grappled (escape DC your spell save DC).";
        } else {
            c.speed = "10 ft., fly 60 ft.";
            c.abilities = {6, 16, 13, 8, 14, 11};
            attack("Shred", pb + wisMod, "1d4+3" + withSign(bonus) + " slashing", "5 ft.");
            c.notes = "Flyby: doesn't provoke opportunity attacks when it flies out of reach.";
        }
        c.notes += " Acts on your turn; takes the Dodge action unless you command it (2024: as part of your Attack "
                   "action or a bonus action).";
    } else if (name == "Drake Companion") {
        const int level = std::max(1, classLevel(owner, "Ranger"));
        c.armorClass = 14 + pb;
        c.maxHp = 5 + 5 * level;
        c.speed = level >= 7 ? "40 ft., fly 40 ft." : "40 ft.";
        c.abilities = {16, 12, 15, 8, 14, 8};
        attack("Bite", pb + wisMod, "1d6" + withSign(pb) + " piercing" + (level >= 7 ? " + 1d6 essence" : ""), "5 ft.");
        c.notes = "Draconic Essence: acid, cold, fire, lightning or poison; resistant to it. Infused Strikes: 1d6 of "
                  "that type on your hit (bonus action).";
    } else {
        return std::nullopt;
    }
    c.maxHp = std::max(1, c.maxHp);
    c.hp = c.maxHp;
    return c;
}

WildShape wildShapeFrom(const Monster& m) {
    WildShape w;
    w.name = m.name;
    w.monster = m.key();
    w.armorClass = m.armorClass;
    w.speed = m.speed;
    w.physical = {m.stats[0], m.stats[1], m.stats[2]};
    w.attacks = monsterAttacks(m);
    w.maxHp = w.hp = std::max(1, m.hitPoints);
    return w;
}

namespace {
double crNumber(const std::string& cr) {
    if (cr == "1/8") return 0.125;
    if (cr == "1/4") return 0.25;
    if (cr == "1/2") return 0.5;
    return std::atof(cr.c_str());
}
std::string challengeText(double cr) {
    if (cr == 0.125) return "1/8";
    if (cr == 0.25) return "1/4";
    if (cr == 0.5) return "1/2";
    return std::to_string(static_cast<int>(cr));
}
struct ShapeLimit {
    double cr = -1; // -1: can't Wild Shape yet
    bool fly = false, swim = false;
};
ShapeLimit shapeLimit(const Character& c) {
    int level = 0;
    bool moon = false;
    for (const auto& k : c.classes)
        if (toLower(k.name) == "druid") {
            level += k.level;
            moon = moon || toLower(k.subclass).find("moon") != std::string::npos;
        }
    ShapeLimit l;
    if (level < 2) return l;
    const bool rules2024 = c.edition == 2024;
    l.cr = level >= 8 ? 1 : level >= 4 ? 0.5 : 0.25;
    l.fly = level >= 8;
    l.swim = rules2024 || level >= 4;
    if (moon) l.cr = std::max(l.cr, static_cast<double>(std::max(1, level / 3)) /* whole CRs */);
    return l;
}
} // namespace

std::string wildShapeLimit(const Character& c) {
    const ShapeLimit l = shapeLimit(c);
    if (l.cr < 0) return "Druid level 2 needed";
    std::string text = "CR " + challengeText(l.cr) + " or lower";
    if (!l.fly) text += !l.swim ? ", no flying or swimming speed" : ", no flying speed";
    return text;
}

bool canWildShapeInto(const Character& c, const Monster& m, std::string* why) {
    const auto fail = [why](const std::string& text) {
        if (why) *why = text;
        return false;
    };
    const ShapeLimit l = shapeLimit(c);
    if (l.cr < 0) return fail("Wild Shape needs Druid level 2");
    if (toLower(m.sizeType).find("beast") == std::string::npos) return fail("Not a beast");
    if (crNumber(m.challenge) > l.cr) return fail("CR " + m.challenge + " is above " + challengeText(l.cr));
    const std::string speed = toLower(m.speed);
    if (!l.fly && speed.find("fly") != std::string::npos) return fail("Flying speed not allowed yet");
    if (!l.swim && speed.find("swim") != std::string::npos) return fail("Swimming speed not allowed yet");
    return true;
}

bool companionNeedsRescale(const Companion& m, const Character& owner) {
    if (m.scaling.empty()) return false;
    const auto fresh = classCompanion(m.scaling, owner);
    if (!fresh) return false;
    if (fresh->armorClass != m.armorClass || fresh->maxHp != m.maxHp) return true;
    for (const auto& a : fresh->attacks)
        for (const auto& b : m.attacks)
            if (a.name == b.name && (a.toHit != b.toHit || a.damage != b.damage)) return true;
    return false;
}

void rescaleCompanion(Companion& m, const Character& owner) {
    const auto fresh = classCompanion(m.scaling, owner);
    if (!fresh) return;
    const int lost = m.maxHp - m.hp;
    m.armorClass = fresh->armorClass;
    m.maxHp = fresh->maxHp;
    m.hp = std::clamp(m.maxHp - lost, 0, m.maxHp);
    m.speed = fresh->speed;
    for (const auto& a : fresh->attacks)
        for (auto& b : m.attacks)
            if (a.name == b.name) {
                b.toHit = a.toHit;
                b.damage = a.damage;
            }
}

} // namespace dnd
