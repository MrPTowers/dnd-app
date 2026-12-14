#include "core/character_pdf.h"

#include "core/pdf.h"
#include "core/text.h"

#include <algorithm>
#include <cstdio>
#include <regex>

namespace dnd {

namespace {

constexpr double kMargin = 36, kBottom = 760, kRight = PdfDocument::kWidth - kMargin;

std::string signedNumber(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

// Markdown-ish feature text as plain lines: no emphasis marks, table rows kept as "a | b".
std::string plain(const std::string& text) {
    std::string t = std::regex_replace(text, std::regex(R"(\*\*|__|`|^#+\s*)"), "");
    t = std::regex_replace(t, std::regex(R"(\{@\w+ ([^|}]*)[^}]*\})"), "$1"); // 5etools tags
    t = std::regex_replace(t, std::regex(R"(^\|?\s*:?-{3,}.*$)", std::regex::multiline), "");
    return t;
}

std::string joined(const std::vector<std::string>& list) {
    std::string s;
    for (const auto& v : list) s += (s.empty() ? "" : ", ") + v;
    return s.empty() ? "None" : s;
}

std::string weightText(double w) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.4g lb", w);
    return buf;
}

// Draws down the page, starting a new page when the next block doesn't fit.
struct Flow {
    PdfDocument& pdf;
    double y = kMargin;
    void need(double h) {
        if (y + h > kBottom) {
            pdf.newPage();
            y = kMargin;
        }
    }
    void heading(const std::string& title) {
        need(34);
        y += 14;
        pdf.text(kMargin, y, title, 11, true, 0.15);
        pdf.line(kMargin, y + 4, kRight, y + 4, 0.75, 0.5);
        y += 16;
    }
    // A titled block: the name in bold on its own line, the text below it at full width.
    void block(const std::string& name, const std::string& text, double size = 8) {
        need(size * 2 + 10);
        pdf.text(kMargin, y, name, size + 0.5, true);
        y += size + 4;
        for (const auto& l : PdfDocument::wrap(plain(text), size, kRight - kMargin - 8)) {
            need(size + 3);
            pdf.text(kMargin + 8, y, l, size, false, 0.15);
            y += size + 3;
        }
        y += 4;
    }
    // A paragraph, optionally led by a bold name.
    void paragraph(const std::string& name, const std::string& text, double size = 8.5) {
        const double lead = name.empty() ? 0 : PdfDocument::textWidth(name + "  ", size, true);
        std::vector<std::string> lines = PdfDocument::wrap(plain(text), size, kRight - kMargin - lead);
        if (lines.empty()) lines.emplace_back();
        need(size + 4);
        if (!name.empty()) pdf.text(kMargin, y, name, size, true);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (i > 0) need(size + 3);
            pdf.text(kMargin + lead, y, lines[i], size);
            y += size + 3;
        }
        y += 3;
    }
};

void statBox(PdfDocument& pdf, double x, double y, double w, const std::string& label, const std::string& value,
             const std::string& sub = "") {
    pdf.box(x, y, w, 44);
    pdf.text(x + (w - PdfDocument::textWidth(label, 6.5)) / 2, y + 10, label, 6.5, false, 0.35);
    pdf.text(x + (w - PdfDocument::textWidth(value, 15, true)) / 2, y + 29, value, 15, true);
    if (!sub.empty()) pdf.text(x + (w - PdfDocument::textWidth(sub, 6)) / 2, y + 39, sub, 6, false, 0.35);
}

} // namespace

std::string characterSheetPdf(const Character& c) {
    PdfDocument pdf;
    pdf.newPage();
    // Header.
    pdf.text(kMargin, 52, c.name.empty() ? "Unnamed character" : c.name, 20, true);
    std::string line = "Level " + std::to_string(c.level()) + " " + c.classLine();
    for (const auto* part : {&c.species, &c.background, &c.alignment})
        if (!part->empty()) line += "  \xc2\xb7  " + *part;
    pdf.text(kMargin, 68, line, 9, false, 0.25);
    std::string meta = (c.edition == 2024 ? "2024 rules" : "2014 rules");
    if (!c.player.empty()) meta += "  \xc2\xb7  Player: " + c.player;
    if (c.experience > 0) meta += "  \xc2\xb7  " + std::to_string(c.experience) + " XP";
    pdf.text(kMargin, 80, meta, 8, false, 0.4);
    pdf.line(kMargin, 87, kRight, 87, 1, 0.3);

    // Combat numbers.
    std::string hitDice;
    for (const auto& k : c.classes)
        hitDice +=
            (hitDice.empty() ? "" : " + ") + std::to_string(k.level - k.hitDiceUsed) + "d" + std::to_string(k.hitDie);
    const std::vector<std::array<std::string, 3>> stats = {
        {"ARMOR CLASS", std::to_string(effectiveArmorClass(c)), ""},
        {"INITIATIVE", signedNumber(c.initiative()), ""},
        {"SPEED", std::to_string(currentSpeed(c)), "ft."},
        {"PROFICIENCY", signedNumber(c.proficiencyBonus()), ""},
        {"HIT POINTS", std::to_string(c.hp) + "/" + std::to_string(c.currentMaxHp()),
         c.tempHp > 0 ? "+" + std::to_string(c.tempHp) + " temp" : ""},
        {"HIT DICE", hitDice.empty() ? "-" : hitDice, "left"},
        {"PASSIVE PERC.", std::to_string(c.passivePerception()), ""}};
    const double gap = 6, bw = (kRight - kMargin - gap * (stats.size() - 1)) / stats.size();
    for (std::size_t i = 0; i < stats.size(); ++i)
        statBox(pdf, kMargin + i * (bw + gap), 96, bw, stats[i][0], stats[i][1], stats[i][2]);

    // Left column: abilities with saves, then skills.
    static const char* names[] = {"STRENGTH", "DEXTERITY", "CONSTITUTION", "INTELLIGENCE", "WISDOM", "CHARISMA"};
    double ly = 152;
    const double lw = 168;
    for (int a = 0; a < 6; ++a) {
        const auto ab = static_cast<Ability>(a);
        pdf.box(kMargin, ly, lw, 30);
        pdf.text(kMargin + 6, ly + 11, names[a], 7, true, 0.3);
        pdf.text(kMargin + 6, ly + 25, signedNumber(c.modifier(ab)), 13, true);
        pdf.text(kMargin + 40, ly + 25, std::to_string(c.score(ab)), 9, false, 0.35);
        const std::string save = std::string(c.saveProficient[static_cast<std::size_t>(a)] ? "\xe2\x80\xa2 " : "") +
                                 "Save " + signedNumber(c.saveBonus(ab));
        pdf.text(kMargin + lw - 6 - PdfDocument::textWidth(save, 8), ly + 25, save, 8);
        ly += 34;
    }
    ly += 6;
    pdf.text(kMargin, ly, "SKILLS", 8, true, 0.3);
    ly += 11;
    static const char* abbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    for (const auto& sk : characterSkills()) {
        int prof = 0;
        for (const auto& [name, level] : c.skills)
            if (name == sk.name) prof = level;
        const std::string mark = prof == 2 ? "\xe2\x80\xa2\xe2\x80\xa2" : prof == 1 ? "\xe2\x80\xa2" : "";
        pdf.text(kMargin + 2, ly, mark, 8);
        pdf.text(kMargin + 14, ly, signedNumber(c.skillBonus(sk.name)), 8, true);
        pdf.text(kMargin + 36, ly, std::string(sk.name) + " (" + abbr[sk.ability] + ")", 8);
        ly += 11;
    }
    if (!c.saveNotes.empty()) {
        ly += 4;
        for (const auto& l : PdfDocument::wrap("Saves: " + joined(c.saveNotes), 7, lw)) {
            pdf.text(kMargin, ly, l, 7, false, 0.3);
            ly += 9;
        }
    }

    // Right column: attacks, proficiencies and defenses.
    const double rx = kMargin + lw + 14, rw = kRight - rx;
    double ry = 160;
    pdf.text(rx, ry, "ATTACKS", 8, true, 0.3);
    ry += 12;
    pdf.text(rx, ry, "Name", 7, true, 0.4);
    pdf.text(rx + rw * 0.42, ry, "Hit / DC", 7, true, 0.4);
    pdf.text(rx + rw * 0.56, ry, "Damage", 7, true, 0.4);
    pdf.text(rx + rw * 0.82, ry, "Range", 7, true, 0.4);
    ry += 4;
    const std::vector<CharacterAttack> attacks = sheetAttacks(c); // with Unarmed Strike (#490)
    for (const auto& a : attacks) {
        if (ry > 520) break;
        pdf.line(rx, ry, kRight, ry, 0.3, 0.8);
        ry += 10;
        pdf.text(rx, ry, a.name, 8, true);
        pdf.text(rx + rw * 0.42, ry, a.toHit, 8);
        const auto damage = PdfDocument::wrap(a.damage, 8, rw * 0.25);
        pdf.text(rx + rw * 0.56, ry, damage.empty() ? "" : damage[0], 8);
        pdf.text(rx + rw * 0.82, ry, a.range, 7.5);
        std::string notes = a.notes;
        if (const std::string m = attackMastery(c, a); !m.empty())
            notes += (notes.empty() ? "" : "; ") + ("Mastery: " + m);
        if (!notes.empty())
            for (const auto& l : PdfDocument::wrap(notes, 6.5, rw)) {
                ry += 8;
                pdf.text(rx, ry, l, 6.5, false, 0.4);
            }
        ry += 4;
    }
    if (attacks.empty()) {
        ry += 10;
        pdf.text(rx, ry, "None", 8, false, 0.4);
    }
    ry += 14;
    const auto field = [&](const std::string& label, const std::string& value) {
        pdf.text(rx, ry, label, 7, true, 0.3);
        ry += 10;
        for (const auto& l : PdfDocument::wrap(value, 8, rw)) {
            pdf.text(rx, ry, l, 8);
            ry += 10;
        }
        ry += 3;
    };
    pdf.text(rx, ry, "PROFICIENCIES & TRAINING", 8, true, 0.3);
    ry += 12;
    field("Armor", joined(c.armorProficiencies));
    field("Weapons", joined(c.weaponProficiencies));
    field("Tools", joined(c.toolProficiencies));
    field("Languages", joined(c.languages));
    if (!c.senses.empty()) field("Senses", joined(c.senses));
    if (!c.masteries.empty()) field("Weapon Mastery", joined(c.masteries));
    if (!c.resistances.empty()) field("Resistances", joined(c.resistances));
    if (!c.immunities.empty()) field("Immunities", joined(c.immunities));
    if (!c.vulnerabilities.empty()) field("Vulnerabilities", joined(c.vulnerabilities));
    if (!c.conditions.empty()) field("Conditions", joined(c.conditions));

    Flow flow{pdf, std::max(ly, ry) + 6};
    // Limited-use resources.
    if (!c.resources.empty()) {
        flow.heading("Limited uses");
        for (const auto& r : c.resources)
            flow.paragraph(r.name, std::to_string(r.max - r.used) + " of " + std::to_string(r.max) + " left (" +
                                       (r.shortRest ? "short rest" : "long rest") + ")");
    }
    // Features.
    if (!c.features.empty()) {
        flow.heading("Features & traits");
        for (const auto& f : c.features) flow.block(f.name + (f.source.empty() ? "" : " (" + f.source + ")"), f.text);
    }
    // Spells.
    if (!c.spells.empty()) {
        flow.heading("Spells");
        std::string casting;
        if (!c.spellcastingAbility.empty()) {
            std::string ab = c.spellcastingAbility;
            for (char& ch : ab) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            casting = "Spellcasting ability " + ab + "  \xc2\xb7  Save DC " + std::to_string(c.spellSaveDc()) +
                      "  \xc2\xb7  Spell attack " + signedNumber(c.spellAttackBonus());
        }
        std::string slots;
        for (int l = 0; l < 9; ++l)
            if (c.slotsMax[static_cast<std::size_t>(l)] > 0)
                slots +=
                    (slots.empty() ? "Slots: " : "   ") + std::to_string(l + 1) + ": " +
                    std::to_string(c.slotsMax[static_cast<std::size_t>(l)] - c.slotsUsed[static_cast<std::size_t>(l)]) +
                    "/" + std::to_string(c.slotsMax[static_cast<std::size_t>(l)]);
        if (c.pactSlots > 0)
            slots += (slots.empty() ? "" : "   ") + std::string("Pact: ") + std::to_string(c.pactSlots - c.pactUsed) +
                     "/" + std::to_string(c.pactSlots) + " (level " + std::to_string(c.pactLevel) + ")";
        if (!casting.empty()) flow.paragraph("", casting);
        if (!slots.empty()) flow.paragraph("", slots);
        static const char* levels[] = {"Cantrips",  "1st level", "2nd level", "3rd level", "4th level",
                                       "5th level", "6th level", "7th level", "8th level", "9th level"};
        for (int l = 0; l <= 9; ++l) {
            std::string list;
            for (const auto& s : c.spells)
                if (s.level == l)
                    list += (list.empty() ? "" : ", ") + s.name +
                            (s.alwaysPrepared      ? " (always)"
                             : l > 0 && s.prepared ? " (P)"
                                                   : "");
            if (!list.empty()) flow.paragraph(std::string(levels[l]) + ":", list);
        }
        flow.paragraph("", "(P) prepared  \xc2\xb7  (always) always prepared", 7);
    }
    // Inventory, by container.
    flow.heading("Inventory");
    {
        static const char* coinNames[] = {"CP", "SP", "EP", "GP", "PP"};
        std::string coins;
        for (std::size_t i = 0; i < 5; ++i)
            if (c.coins[i] > 0) coins += (coins.empty() ? "" : "   ") + std::to_string(c.coins[i]) + " " + coinNames[i];
        flow.paragraph("Coins:", coins.empty() ? "none" : coins);
        flow.paragraph("Carried weight:", weightText(carriedWeight(c)) + " of " +
                                              std::to_string(c.abilities[Str] * 15) + " lb (STR x 15)");
        const auto isBox = [&](const std::string& name, const CharacterItem* self) {
            return std::any_of(c.items.begin(), c.items.end(), [&](const CharacterItem& it) {
                return &it != self && it.name == name && containerRule(it);
            });
        };
        const auto rows = [&](const std::string& title, const std::vector<const CharacterItem*>& items) {
            if (items.empty()) return;
            flow.need(24);
            flow.y += 4;
            pdf.text(kMargin, flow.y, title, 8.5, true, 0.25);
            flow.y += 11;
            for (const auto* it : items) {
                flow.need(11);
                std::string name = it->name + (it->equipped ? "  (equipped)" : "") + (it->attuned ? "  (attuned)" : "");
                pdf.text(kMargin + 8, flow.y, name, 8);
                pdf.text(kRight - 120, flow.y, "x" + std::to_string(it->quantity), 8);
                if (it->weight > 0)
                    pdf.text(kRight - 70, flow.y, weightText(it->weight * it->quantity), 8, false, 0.35);
                flow.y += 11;
            }
        };
        std::vector<const CharacterItem*> carried;
        for (const auto& it : c.items)
            if (!isBox(it.container, &it)) carried.push_back(&it);
        rows("Equipment", carried);
        for (const auto& box : c.items) {
            const auto rule = containerRule(box);
            if (!rule) continue;
            std::vector<const CharacterItem*> inside;
            for (const auto& it : c.items)
                if (&it != &box && it.container == box.name) inside.push_back(&it);
            std::string title = box.name + " (" + std::to_string(inside.size()) + ")  " +
                                weightText(containerContentsWeight(c, box.name)) +
                                (rule->capacity > 0 ? " of " + weightText(rule->capacity) : "");
            if (!inside.empty()) rows(title, inside);
        }
        if (c.items.empty()) flow.paragraph("", "No items.");
    }
    // The Background tab: characteristics, personality, appearance and connections.
    if (!c.details.empty()) {
        const auto& d = c.details;
        flow.heading("Background");
        std::string line;
        for (const auto& [label, value] : std::vector<std::pair<const char*, std::string>>{{"Gender", d.gender},
                                                                                           {"Age", d.age},
                                                                                           {"Height", d.height},
                                                                                           {"Weight", d.weight},
                                                                                           {"Eyes", d.eyes},
                                                                                           {"Hair", d.hair},
                                                                                           {"Skin", d.skin},
                                                                                           {"Size", d.size},
                                                                                           {"Faith", d.faith}})
            if (!value.empty()) line += (line.empty() ? "" : "   ") + std::string(label) + ": " + value;
        if (!line.empty()) flow.paragraph("", line);
        for (const auto& [label, value] :
             std::vector<std::pair<const char*, std::string>>{{"Personality Traits", d.traits},
                                                              {"Ideals", d.ideals},
                                                              {"Bonds", d.bonds},
                                                              {"Flaws", d.flaws},
                                                              {"Appearance", d.appearance},
                                                              {"Organizations", d.organizations},
                                                              {"Allies", d.allies},
                                                              {"Enemies", d.enemies},
                                                              {"Backstory", d.backstory}})
            if (!trim(value).empty()) flow.block(label, value);
    }
    // The player's notes (never the DM's).
    if (!trim(c.notes).empty()) {
        flow.heading("Notes");
        flow.paragraph("", c.notes);
    }
    return pdf.bytes();
}

} // namespace dnd
