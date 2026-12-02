// Monster builder: start blank or from any monster, edit the stat block, get a challenge rating
// from the 2014 DMG table (both editions), and save it as a stat block note, which the encounter
// tracker and the Reference pick up as a homebrew monster.

#include "core/campaign.h" // safeNoteName
#include "core/cr_calc.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct BuilderState {
    dnd::Statblock draft;
    std::string traits, actions, bonus, reactions, legendary; // "Name: description" per line
    dnd::CrInput cr;
    int pick = -1;
    std::vector<std::string> names; // monster picker labels
    int namesFor = -1;
};

BuilderState& state() {
    static BuilderState s = [] {
        BuilderState b;
        b.draft.name = "";
        b.draft.sizeType = "Medium humanoid";
        b.draft.challenge = "1";
        return b;
    }();
    return s;
}

std::string featuresText(const dnd::Statblock::Features& f) {
    std::string out;
    for (const auto& [name, desc] : f) out.append(name).append(": ").append(desc).append("\n");
    return out;
}

dnd::Statblock::Features parseFeatures(const std::string& text) {
    dnd::Statblock::Features out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = dnd::trim(line);
        if (line.empty()) continue;
        const auto colon = line.find(':');
        if (colon == std::string::npos)
            out.emplace_back(line, "");
        else
            out.emplace_back(dnd::trim(line.substr(0, colon)), dnd::trim(line.substr(colon + 1)));
    }
    return out;
}

void startFrom(BuilderState& s, const dnd::Monster& m) {
    s.draft = dnd::statblockFromMonster(m);
    s.draft.name = m.name + " (variant)";
    s.traits = featuresText(s.draft.traits);
    s.actions = featuresText(s.draft.actions);
    s.bonus = featuresText(s.draft.bonusActions);
    s.reactions = featuresText(s.draft.reactions);
    s.legendary = featuresText(s.draft.legendary);
    s.cr.hitPoints = m.hitPoints;
    s.cr.armorClass = m.armorClass;
    s.cr.damagePerRound = dnd::estimateDamagePerRound(m);
    const int hit = dnd::estimateAttackBonus(m), dc = dnd::estimateSaveDc(m);
    s.cr.useSaveDc = hit == 0 && dc > 0;
    s.cr.attackBonus = s.cr.useSaveDc ? dc : std::max(hit, 0);
    s.cr.defenses = !m.immune.empty()   ? dnd::DamageDefenses::Immune
                    : !m.resist.empty() ? dnd::DamageDefenses::Resistant
                                        : dnd::DamageDefenses::None;
}

void save(BuilderState& s, bool overwrite) {
    VaultStore& vault = vaultStore();
    dnd::Statblock sb = s.draft;
    sb.name = dnd::trim(sb.name);
    sb.traits = parseFeatures(s.traits);
    sb.actions = parseFeatures(s.actions);
    sb.bonusActions = parseFeatures(s.bonus);
    sb.reactions = parseFeatures(s.reactions);
    sb.legendary = parseFeatures(s.legendary);
    const std::string folder = LayoutFolder("monster");
    const std::string rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(sb.name) + ".md";
    const std::string full = vault.index().absolutePath(rel);
    if (!overwrite && dnd::fileStamp(full).exists) {
        ui::RequestConfirm("Replace " + rel + "?", "A note with that name already exists.", "Replace",
                           [] { save(state(), true); });
        return;
    }
    const std::string text =
        "---\ntags:\n  - monster\n  - dnd-toolbox/monster\n---\n# " + sb.name + "\n\n" + dnd::statblockBlock(sb);
    std::string error;
    if (!dnd::writeFileAtomic(full, text, &error)) {
        Toast("Couldn't save: " + error, ToastKind::Error);
        return;
    }
    vault.refreshSoon();
    Toast("Saved " + rel + ": add it to encounters from Add monster", ToastKind::Success);
}

void DrawCr(BuilderState& s) {
    const Palette& p = palette();
    dnd::CrInput& in = s.cr;
    in.hitPoints = s.draft.hitPoints;
    in.armorClass = s.draft.armorClass;
    const float w = ImGui::GetFontSize() * 7;
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("Damage per round", &in.damagePerRound);
    in.damagePerRound = std::clamp(in.damagePerRound, 0, 999);
    ImGui::SameLine();
    ui::HelpMarker("Average damage over three rounds of its best attacks or abilities, with every attack hitting. "
                   "Starting from a monster fills in an estimate.");
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt(in.useSaveDc ? "Save DC" : "Attack bonus", &in.attackBonus);
    in.attackBonus = std::clamp(in.attackBonus, 0, 30);
    ImGui::SameLine();
    ImGui::Checkbox("Uses a save DC", &in.useSaveDc);
    int defenses = static_cast<int>(in.defenses);
    static const char* const labels[] = {"No resistances", "Resistant", "Immune"};
    if (ui::SegmentedControl("##defenses", labels, 3, &defenses))
        in.defenses = static_cast<dnd::DamageDefenses>(defenses);
    ui::Tooltip("Resistance or immunity to most damage (e.g. nonmagical weapons) raises its effective hit points");
    const dnd::CrResult r = dnd::calculateCr(in);
    ImGui::Spacing();
    ImGui::Text("Defensive CR %s", r.defensive.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(%d effective HP, AC %d)", r.effectiveHp, in.armorClass);
    ImGui::Text("Offensive CR %s", r.offensive.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(%d damage, %s%d)", in.damagePerRound, in.useSaveDc ? "DC " : "+", in.attackBonus);
    ImGui::TextColored(p.accent, ICON_FA_SCALE_BALANCED "  Suggested CR %s", r.final.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Use it")) s.draft.challenge = r.final;
    ImGui::TextColored(p.textMuted, "Typical at CR %s: AC %d, +%d to hit, save DC %d, proficiency +%d.",
                       r.final.c_str(), r.expectedAc, r.expectedAttack, r.expectedDc, r.proficiency);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(p.textMuted, "From the 2014 DMG table, used for both editions. 2024 monsters often deal more "
                                    "damage for their CR.");
    ImGui::PopTextWrapPos();
}

} // namespace

void DrawMonsterBuilderPage(ToolContext& /*ctx*/) {
    BuilderState& s = state();
    const Palette& p = palette();
    FiveToolsStore& five = fiveTools();
    five.ensureLoaded();
    const auto& monsters = MonstersForEdition();
    if (s.namesFor != five.generation || s.names.size() != monsters.size()) {
        s.namesFor = five.generation;
        s.names.clear();
        s.names.reserve(monsters.size());
        for (const auto* m : monsters) s.names.push_back(m->name + " (" + m->source + ", CR " + m->challenge + ")");
    }
    // Start from.
    s.pick = -1;
    if (ui::SearchCombo("##start", s.names, &s.pick, "Start from a monster...", ImGui::GetFontSize() * 20) &&
        s.pick >= 0)
        startFrom(s, *monsters[static_cast<std::size_t>(s.pick)]);
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FILE "  Blank")) {
        s = BuilderState{};
        s.draft.sizeType = "Medium humanoid";
        s.draft.challenge = "1";
    }
    if (five.loading()) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "Loading monsters...");
    }
    ImGui::Spacing();

    const float avail = ImGui::GetContentRegionAvail().x;
    const bool two = avail > ImGui::GetFontSize() * 50;
    const float left = two ? (avail - ImGui::GetStyle().ItemSpacing.x) * 0.58f : avail;
    ImGui::BeginChild("##mb_left", ImVec2(left, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("statblock", "Stat block", ICON_FA_DRAGON);
    dnd::Statblock& d = s.draft;
    const float field = ImGui::GetFontSize() * 14;
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("Name", "Ashen Ogre", &d.name);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Size and type", &d.sizeType);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Alignment", &d.alignment);
    const float small = ImGui::GetFontSize() * 6;
    ImGui::SetNextItemWidth(small);
    ImGui::InputInt("AC", &d.armorClass);
    d.armorClass = std::clamp(d.armorClass, 1, 30);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(small);
    ImGui::InputInt("HP", &d.hitPoints);
    d.hitPoints = std::clamp(d.hitPoints, 1, 9999);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(small);
    ImGui::InputText("Hit dice", &d.hitDice);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Speed", &d.speed);
    static const char* const abilities[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    for (int i = 0; i < 6; ++i) {
        if (i) ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.2f);
        ImGui::DragInt(abilities[i], &d.stats[static_cast<std::size_t>(i)], 0.2f, 1, 30);
    }
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Senses", &d.senses);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Languages", &d.languages);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Resistances", &d.resistances);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Immunities", &d.immunities);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Vulnerabilities", &d.vulnerabilities);
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("Condition immunities", &d.conditionImmunities);
    ImGui::SetNextItemWidth(small);
    ImGui::InputText("CR", &d.challenge);
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%d XP", dnd::xpForChallenge(d.challenge));
    auto features = [](const char* label, std::string* text) {
        ui::SectionLabel(label);
        ImGui::InputTextMultiline((std::string("##") + label).c_str(), text,
                                  ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4.5f));
    };
    ImGui::Spacing();
    ImGui::TextColored(p.textMuted, "One per line: \"Name: description\"");
    features("Traits", &s.traits);
    features("Actions", &s.actions);
    features("Bonus actions", &s.bonus);
    features("Reactions", &s.reactions);
    features("Legendary actions", &s.legendary);
    ui::EndCard();
    ImGui::EndChild();
    if (two) ImGui::SameLine();
    ImGui::BeginChild("##mb_right", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("cr", "Challenge rating", ICON_FA_SCALE_BALANCED);
    DrawCr(s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("save", "Save", ICON_FA_FLOPPY_DISK);
    const bool ready = vaultStore().ready() && !dnd::trim(d.name).empty();
    ImGui::BeginDisabled(!ready);
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save as a stat block note")) save(s, false);
    ImGui::EndDisabled();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(p.textMuted, vaultStore().ready()
                                        ? "Saved in your vault's monster folder as a Fantasy Statblocks note. It shows "
                                          "up as a homebrew monster in Add monster and the Reference."
                                        : "Connect your vault to save monsters.");
    ImGui::PopTextWrapPos();
    ui::EndCard();
    ImGui::EndChild();
}

} // namespace MyApp
