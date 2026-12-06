#include "ui/monsters.h"

#include "core/ability_scores.h"
#include "core/dice_roller.h"
#include "core/settings.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <imgui_internal.h> // DC.CurrLineTextBaseOffset

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace MyApp {

// Rolls a formula for the stat block card: toast + roll history. Returns false if invalid.
// Goes to TaleSpire instead when `target` (or the Settings choice) says so.
static bool RollForMonster(ToolContext& ctx, const std::string& who, const std::string& what,
                           const std::string& formula, RollTarget target = RollTarget::Default);

namespace {

struct MonsterCache {
    int generation = -1;
    int edition = 0;
    std::unordered_map<std::string, const dnd::Monster*> byKey;
    std::vector<const dnd::Monster*> forEdition;
};

MonsterCache& cache() {
    static MonsterCache c;
    FiveToolsStore& store = fiveTools();
    store.ensureLoaded();
    const int edition = settings().rulesEdition;
    if (c.generation != store.generation || c.edition != edition) {
        c.generation = store.generation;
        c.edition = edition;
        c.byKey.clear();
        c.forEdition.clear();
        for (const auto& m : store.data.monsters) {
            c.byKey[m.key()] = &m;
            if (dnd::monsterInEdition(m, edition)) c.forEdition.push_back(&m);
        }
    }
    return c;
}

// Draws text segments, wrapping between words; roll segments are clickable.
// Where text drawn by hand goes: the cursor, lowered like ImGui's own text when the line is
// aligned to frames (e.g. after a button), so links sit level with the words around them.
ImVec2 TextPos() {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    return ImVec2(pos.x, pos.y + ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset);
}

void DrawSegments(ToolContext& ctx, const std::vector<dnd::TextSegment>& segments, const std::string& who,
                  const std::string& what) {
    const Palette& p = palette();
    const float left = ImGui::GetCursorScreenPos().x;
    const float right = left + ImGui::GetContentRegionAvail().x;
    bool first = true;
    int id = 0;
    auto place = [&](float width) {
        if (!first) {
            ImGui::SameLine(0, 0);
            if (ImGui::GetCursorScreenPos().x + width > right && ImGui::GetCursorScreenPos().x > left + 1.0f) {
                ImGui::NewLine();
                return true;
            }
        }
        first = false;
        return false;
    };
    for (const auto& seg : segments) {
        if (!seg.roll.empty()) {
            const ImVec2 size = ImGui::CalcTextSize(seg.text.c_str());
            place(size.x);
            ImGui::PushID(id++);
            const ImVec2 pos = TextPos();
            ImGui::InvisibleButton("##roll",
                                   ImVec2(std::max(size.x, 1.0f), size.y + pos.y - ImGui::GetCursorScreenPos().y));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const bool hovered = ImGui::IsItemHovered();
            dl->AddRectFilled(ImVec2(pos.x - 2, pos.y), ImVec2(pos.x + size.x + 2, pos.y + size.y),
                              ImGui::GetColorU32(ui::WithAlpha(p.success, hovered ? 0.28f : 0.12f)), 3.0f);
            dl->AddText(pos, ImGui::GetColorU32(p.success), seg.text.c_str());
            if (hovered) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ui::ShowTooltip(("Roll " + seg.roll + "\n" + OtherRollTargetHint()).c_str());
            }
            if (ImGui::IsItemClicked()) RollForMonster(ctx, who, what, seg.roll);
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                RollForMonster(ctx, who, what, seg.roll, OtherRollTarget());
            ImGui::PopID();
            continue;
        }
        ImFont* font = seg.bold && fonts().bold       ? fonts().bold
                       : seg.italic && fonts().italic ? fonts().italic
                                                      : fonts().ui;
        ImGui::PushFont(font, 0.0f);
        std::string word;
        const bool link = !seg.link.empty();
        auto flush = [&]() {
            if (word.empty()) return;
            const ImVec2 size = ImGui::CalcTextSize(word.c_str());
            if (place(size.x) && word == " ") {
                word.clear();
                return;
            }
            if (link) {
                // Reference link: accent colour, underline on hover, click opens the Reference page.
                ImGui::PushID(id++);
                const ImVec2 pos = TextPos();
                ImGui::InvisibleButton("##link",
                                       ImVec2(std::max(size.x, 1.0f), size.y + pos.y - ImGui::GetCursorScreenPos().y));
                const bool hovered = ImGui::IsItemHovered();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddText(pos, ImGui::GetColorU32(p.accent), word.c_str());
                if (hovered) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    dl->AddLine(ImVec2(pos.x, pos.y + size.y), ImVec2(pos.x + size.x, pos.y + size.y),
                                ImGui::GetColorU32(p.accent));
                    // The entry's card, like D&D Beyond's hover tooltips (a short delay, so passing over text is calm).
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_NoSharedDelay))
                        ShowReferenceHoverCard(ctx, seg.link);
                }
                if (ImGui::IsItemClicked()) OpenReferenceLink(seg.link);
                ImGui::PopID();
            } else {
                ImGui::TextUnformatted(word.c_str());
            }
            word.clear();
        };
        for (char c : seg.text) {
            word += c;
            if (c == ' ') flush();
        }
        flush();
        ImGui::PopFont();
    }
    if (first) ImGui::NewLine();
}

void DrawFeature(ToolContext& ctx, const dnd::MonsterFeature& f, const std::string& who) {
    for (std::size_t i = 0; i < f.text.size(); ++i) {
        std::vector<dnd::TextSegment> segments;
        if (i == 0 && !f.name.empty()) segments.emplace_back(f.name + ". ", "", true);
        const auto rest = dnd::monsterTextSegments(f.text[i]);
        segments.insert(segments.end(), rest.begin(), rest.end());
        DrawSegments(ctx, segments, who, f.name);
        ImGui::Dummy(ImVec2(0, 2));
    }
    if (f.text.empty() && !f.name.empty()) DrawSegments(ctx, {{f.name, "", true}}, who, f.name);
}

void DrawSection(ToolContext& ctx, const char* title, const std::vector<dnd::MonsterFeature>& list,
                 const std::string& who, const std::string& intro = "") {
    if (list.empty()) return;
    ImGui::Spacing();
    {
        ScopedFont font(fonts().heading, 1.05f);
        ImGui::TextColored(palette().danger, "%s", title);
    }
    ImGui::Separator();
    if (!intro.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(palette().textMuted, "%s", intro.c_str());
        ImGui::PopTextWrapPos();
    }
    for (const auto& f : list) DrawFeature(ctx, f, who);
}

void Property(const char* label, const std::string& value) {
    if (value.empty()) return;
    ImGui::PushTextWrapPos(0.0f);
    ImGui::PushFont(fonts().bold ? fonts().bold : fonts().ui, 0.0f);
    ImGui::TextColored(palette().danger, "%s", label);
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextUnformatted(value.c_str());
    ImGui::PopTextWrapPos();
}

} // namespace

void DrawTaggedText(ToolContext& ctx, const std::vector<dnd::TextSegment>& segments, const std::string& who) {
    DrawSegments(ctx, segments, who, "");
}

void DrawTaggedText(ToolContext& ctx, const std::string& text, const std::string& who) {
    DrawSegments(ctx, dnd::monsterTextSegments(text), who, "");
}

const dnd::Monster* FindMonster(const std::string& key) {
    if (key.empty()) return nullptr;
    const auto& byKey = cache().byKey;
    const auto it = byKey.find(key);
    return it == byKey.end() ? nullptr : it->second;
}

const std::vector<const dnd::Monster*>& MonstersForEdition() { return cache().forEdition; }

const dnd::Monster* FindMonsterByName(const std::string& name) {
    if (name.empty()) return nullptr;
    static const std::unordered_map<std::string, std::string> renamed2024 = {{"veteran", "Warrior Veteran"},
                                                                             {"thug", "Tough"},
                                                                             {"acolyte", "Priest Acolyte"},
                                                                             {"apprentice wizard", "Mage Apprentice"},
                                                                             {"bard", "Performer"}};
    std::string wanted = name;
    if (settings().rulesEdition == 2024)
        if (const auto it = renamed2024.find(dnd::toLower(name)); it != renamed2024.end()) wanted = it->second;
    for (const auto* m : cache().forEdition)
        if (dnd::equalsIgnoreCase(m->name, wanted)) return m;
    for (const auto& m : fiveTools().data.monsters)
        if (dnd::equalsIgnoreCase(m.name, name)) return &m;
    return nullptr;
}

int MonsterSaveBonus(const dnd::Monster& m, int ability) {
    static const char* names[] = {"Str ", "Dex ", "Con ", "Int ", "Wis ", "Cha "};
    const auto index = static_cast<std::size_t>(std::clamp(ability, 0, 5));
    const std::string key = names[index];
    if (const auto pos = m.saves.find(key); pos != std::string::npos)
        return std::atoi(m.saves.c_str() + pos + key.size());
    return dnd::abilityModifier(m.stats[index]);
}

bool RollForMonster(ToolContext& ctx, const std::string& who, const std::string& what, const std::string& formula,
                    RollTarget target) {
    const auto expr = dnd::DiceExpression::parse(formula);
    if (!expr) return false;
    if (RollsGoToTaleSpire(target) &&
        SendRollToTaleSpire(who + (what.empty() || who.empty() ? "" : " ") + what, formula, "encounter"))
        return true;
    const auto r = expr->roll(ctx.rng);
    std::string text = who + (what.empty() ? "" : " - " + what) + ": " + r.breakdown;
    if (r.critical) text += " (natural 20!)";
    if (r.fumble) text += " (natural 1)";
    Toast(ICON_FA_DICE_D20 "  " + text, r.critical ? ToastKind::Success
                                        : r.fumble ? ToastKind::Error
                                                   : ToastKind::Info);
    PushHistory("encounter", ICON_FA_DICE_D20, "Monster", text);
    return true;
}

void DrawMonsterCard(ToolContext& ctx, const dnd::Monster& m, const std::string& who) {
    const Palette& p = palette();
    ImGui::PushID(m.key().c_str());
    {
        ScopedFont font(fonts().heading, 1.3f);
        ImGui::TextColored(p.danger, ICON_FA_DRAGON);
        ImGui::SameLine();
        ImGui::TextUnformatted(m.name.c_str());
    }
    ImGui::SameLine();
    ui::SourceText(m.source, p.textMuted);
    ui::HomebrewMark(m.source);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(p.textMuted, "%s%s%s", m.sizeType.c_str(), m.alignment.empty() ? "" : ", ", m.alignment.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Separator();

    Property("Armor Class", std::to_string(m.armorClass) + (m.armorNote.empty() ? "" : " (" + m.armorNote + ")"));
    Property("Hit Points", std::to_string(m.hitPoints) + (m.hitDice.empty() ? "" : " (" + m.hitDice + ")"));
    if (!m.hitDice.empty()) {
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_DICE, "##hp")) RollForMonster(ctx, who, "Hit points", m.hitDice);
        ui::Tooltip(("Roll " + m.hitDice).c_str());
    }
    Property("Speed", m.speed);
    Property("Initiative", (m.initiativeBonus >= 0 ? "+" : "") + std::to_string(m.initiativeBonus));
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_DICE, "##init"))
        RollForMonster(ctx, who, "Initiative",
                       "1d20" + std::string(m.initiativeBonus >= 0 ? "+" : "") + std::to_string(m.initiativeBonus));
    ImGui::Separator();

    // Abilities: click to roll a check (the save if the monster is proficient).
    static const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    if (ImGui::BeginTable("##abilities", 6, ImGuiTableFlags_SizingStretchSame)) {
        for (int i = 0; i < 6; ++i) {
            ImGui::TableNextColumn();
            const int score = m.stats[static_cast<std::size_t>(i)];
            const int mod = dnd::abilityModifier(score);
            const int save = MonsterSaveBonus(m, i);
            ImGui::TextColored(p.textMuted, "%s", names[i]);
            char label[48];
            std::snprintf(label, sizeof(label), "%d (%+d)##ab%d", score, mod, i);
            if (ImGui::SmallButton(label))
                RollForMonster(ctx, who, std::string(names[i]) + " check",
                               "1d20" + std::string(mod >= 0 ? "+" : "") + std::to_string(mod));
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                RollForMonster(ctx, who, std::string(names[i]) + " save",
                               "1d20" + std::string(save >= 0 ? "+" : "") + std::to_string(save));
            char tip[96];
            std::snprintf(tip, sizeof(tip), "Click: %s check (%+d)\nRight-click: %s save (%+d)", names[i], mod,
                          names[i], save);
            ui::Tooltip(tip);
        }
        ImGui::EndTable();
    }
    ImGui::Separator();
    Property("Saving Throws", m.saves);
    Property("Skills", m.skills);
    Property("Damage Vulnerabilities", m.vulnerableText);
    Property("Damage Resistances", m.resistText);
    Property("Damage Immunities", m.immuneText);
    Property("Condition Immunities", m.conditionImmune);
    Property("Senses",
             m.senses + (m.senses.empty() ? "" : ", ") + "passive Perception " + std::to_string(m.passivePerception));
    Property("Languages", m.languages.empty() ? "-" : m.languages);
    Property("Challenge", m.challenge + " (" + std::to_string(m.xp) + " XP)");

    DrawSection(ctx, "Traits", m.traits, who);
    DrawSection(ctx, "Actions", m.actions, who);
    DrawSection(ctx, "Bonus Actions", m.bonusActions, who);
    DrawSection(ctx, "Reactions", m.reactions, who);
    DrawSection(ctx, "Legendary Actions", m.legendary, who,
                m.legendaryActions > 0 ? "Can take " + std::to_string(m.legendaryActions) +
                                             " legendary actions, one at the end of another creature's turn."
                                       : "");
    if (m.hasLair) ImGui::TextColored(p.textMuted, ICON_FA_DUNGEON "  Has lair actions (initiative 20).");
    ImGui::PopID();
}

} // namespace MyApp
