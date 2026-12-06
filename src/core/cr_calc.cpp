#include "core/cr_calc.h"

#include "core/text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <regex>

namespace dnd {

namespace {

struct Row {
    int prof, ac, hpMax, attack, dprMax, dc;
};
// 2014 DMG, Monster Statistics by Challenge Rating (CR 0, 1/8, 1/4, 1/2, 1 ... 30).
constexpr std::array<Row, 34> kRows = {{
    {2, 13, 6, 3, 1, 13},      {2, 13, 35, 3, 3, 13},     {2, 13, 49, 3, 5, 13},     {2, 13, 70, 3, 8, 13},
    {2, 13, 85, 3, 14, 13},    {2, 13, 100, 3, 20, 13},   {2, 13, 115, 4, 26, 13},   {2, 14, 130, 5, 32, 14},
    {3, 15, 145, 6, 38, 15},   {3, 15, 160, 6, 44, 15},   {3, 15, 175, 6, 50, 15},   {3, 16, 190, 7, 56, 16},
    {4, 16, 205, 7, 62, 16},   {4, 17, 220, 7, 68, 16},   {4, 17, 235, 8, 74, 17},   {4, 17, 250, 8, 80, 17},
    {5, 18, 265, 8, 86, 18},   {5, 18, 280, 8, 92, 18},   {5, 18, 295, 8, 98, 18},   {5, 18, 310, 9, 104, 18},
    {6, 19, 325, 10, 110, 19}, {6, 19, 340, 10, 116, 19}, {6, 19, 355, 10, 122, 19}, {6, 19, 400, 10, 140, 19},
    {7, 19, 445, 11, 158, 20}, {7, 19, 490, 11, 176, 20}, {7, 19, 535, 11, 194, 20}, {7, 19, 580, 12, 212, 21},
    {8, 19, 625, 12, 230, 21}, {8, 19, 670, 12, 248, 21}, {8, 19, 715, 13, 266, 22}, {8, 19, 760, 13, 284, 22},
    {9, 19, 805, 13, 302, 22}, {9, 19, 850, 14, 320, 23},
}};
constexpr int kLast = static_cast<int>(kRows.size()) - 1;

int rowForHp(int hp) {
    for (int i = 0; i <= kLast; ++i)
        if (hp <= kRows[static_cast<std::size_t>(i)].hpMax) return i;
    return kLast;
}

int rowForDpr(int dpr) {
    for (int i = 0; i <= kLast; ++i)
        if (dpr <= kRows[static_cast<std::size_t>(i)].dprMax) return i;
    return kLast;
}

// Every two points above / below the expected value move the CR one step (DMG).
int shift(int index, int value, int expected) {
    const int diff = value - expected;
    return std::clamp(index + (diff >= 0 ? diff / 2 : -((-diff) / 2)), 0, kLast);
}

double crNumber(int index) {
    static const double low[] = {0, 0.125, 0.25, 0.5};
    return index < 4 ? low[index] : index - 3;
}

std::string plain(const std::vector<std::string>& paragraphs) {
    std::string out;
    for (const auto& p : paragraphs) {
        if (!out.empty()) out += " ";
        for (const auto& seg : monsterTextSegments(p)) out += seg.text;
    }
    return out;
}

} // namespace

std::string crText(int index) {
    static const char* const low[] = {"0", "1/8", "1/4", "1/2"};
    index = std::clamp(index, 0, kLast);
    return index < 4 ? low[index] : std::to_string(index - 3);
}

int crIndex(const std::string& cr) {
    const double v = challengeValue(cr);
    if (v < 0) return 0;
    for (int i = 0; i <= kLast; ++i)
        if (std::abs(crNumber(i) - v) < 1e-6) return i;
    return v > 30 ? kLast : 0;
}

CrResult calculateCr(const CrInput& in) {
    CrResult r;
    // Resistances and immunities multiply hit points by the expected CR's bracket.
    const int hpRow = rowForHp(std::max(in.hitPoints, 1));
    double factor = 1.0;
    const double cr = crNumber(hpRow);
    if (in.defenses == DamageDefenses::Resistant) factor = cr <= 4 ? 2.0 : cr <= 10 ? 1.5 : cr <= 16 ? 1.25 : 1.0;
    if (in.defenses == DamageDefenses::Immune) factor = cr <= 10 ? 2.0 : cr <= 16 ? 1.5 : 1.25;
    r.effectiveHp = static_cast<int>(std::lround(std::max(in.hitPoints, 1) * factor));
    int defensive = rowForHp(r.effectiveHp);
    defensive = shift(defensive, in.armorClass, kRows[static_cast<std::size_t>(defensive)].ac);
    int offensive = rowForDpr(std::max(in.damagePerRound, 0));
    const Row& o = kRows[static_cast<std::size_t>(offensive)];
    offensive = shift(offensive, in.attackBonus, in.useSaveDc ? o.dc : o.attack);
    // Average the two CRs (as numbers), then take the nearest CR.
    const double average = (crNumber(defensive) + crNumber(offensive)) / 2.0;
    int best = 0;
    for (int i = 0; i <= kLast; ++i)
        if (std::abs(crNumber(i) - average) < std::abs(crNumber(best) - average) - 1e-9) best = i;
    r.defensive = crText(defensive);
    r.offensive = crText(offensive);
    r.final = crText(best);
    const Row& f = kRows[static_cast<std::size_t>(best)];
    r.expectedAc = f.ac;
    r.expectedAttack = f.attack;
    r.expectedDc = f.dc;
    r.proficiency = f.prof;
    return r;
}

int averageDamage(const std::string& text) {
    static const std::regex dice(R"((\d+)d(\d+)(?:\s*([+-])\s*(\d+))?)");
    double total = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), dice); it != std::sregex_iterator(); ++it) {
        const auto& m = *it;
        const int count = std::stoi(m[1].str()), sides = std::stoi(m[2].str());
        double avg = count * (sides + 1) / 2.0;
        if (m[3].matched) avg += (m[3].str() == "-" ? -1 : 1) * std::stoi(m[4].str());
        total += std::floor(avg);
    }
    return static_cast<int>(total);
}

int estimateDamagePerRound(const Monster& m) {
    int best = 0, attacks = 1;
    for (const auto& a : m.actions) {
        const std::string text = plain(a.text);
        if (toLower(a.name).find("multiattack") != std::string::npos) {
            static const char* const words[] = {"two", "three", "four", "five", "six"};
            const std::string lower = toLower(text);
            for (int i = 0; i < 5; ++i)
                if (lower.find(std::string(words[i]) + " ") != std::string::npos) attacks = std::max(attacks, i + 2);
            continue;
        }
        best = std::max(best, averageDamage(text));
    }
    return best * attacks;
}

int estimateAttackBonus(const Monster& m) {
    static const std::regex hit(R"(\{@hit (\d+)\}|\+(\d+) to hit)");
    int best = 0;
    for (const auto& a : m.actions)
        for (const auto& p : a.text)
            for (auto it = std::sregex_iterator(p.begin(), p.end(), hit); it != std::sregex_iterator(); ++it)
                best = std::max(best, std::stoi((*it)[1].matched ? (*it)[1].str() : (*it)[2].str()));
    return best;
}

int estimateSaveDc(const Monster& m) {
    static const std::regex dc(R"(\{@dc (\d+)\}|DC (\d+))");
    int best = 0;
    for (const auto& a : m.actions)
        for (const auto& p : a.text)
            for (auto it = std::sregex_iterator(p.begin(), p.end(), dc); it != std::sregex_iterator(); ++it)
                best = std::max(best, std::stoi((*it)[1].matched ? (*it)[1].str() : (*it)[2].str()));
    return best;
}

Statblock statblockFromMonster(const Monster& m, bool keepTags) {
    Statblock s;
    s.name = m.name;
    s.armorClass = m.armorClass;
    s.hitPoints = m.hitPoints;
    s.hitDice = m.hitDice;
    s.initiativeModifier = m.initiativeBonus;
    s.stats = m.stats;
    s.challenge = m.challenge;
    s.sizeType = m.sizeType;
    s.alignment = m.alignment;
    s.speed = m.speed;
    s.senses = m.senses;
    s.languages = m.languages;
    s.resistances = m.resistText;
    s.immunities = m.immuneText;
    s.vulnerabilities = m.vulnerableText;
    s.conditionImmunities = m.conditionImmune;
    auto features = [keepTags](const std::vector<MonsterFeature>& in) {
        Statblock::Features out;
        out.reserve(in.size());
        for (const auto& f : in) {
            std::string text;
            if (keepTags)
                for (const auto& p : f.text) text += (text.empty() ? "" : " ") + p;
            else
                text = plain(f.text);
            out.emplace_back(f.name, text);
        }
        return out;
    };
    s.traits = features(m.traits);
    s.actions = features(m.actions);
    s.bonusActions = features(m.bonusActions);
    s.reactions = features(m.reactions);
    s.legendary = features(m.legendary);
    return s;
}

} // namespace dnd
