// Homebrew workshop: the monster form (a stat block with the CR calculator) and the monster's stat block note in the
// vault.

#include "ui/homebrew_page_internal.h"

#include "core/bestiary.h"
#include "core/campaign.h" // safeNoteName
#include "core/cr_calc.h"
#include "core/monster_form.h"
#include "core/reference.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/world_homebrew.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <sstream>

namespace MyApp::hb {

using nlohmann::json;

// ---- Monsters: the form and the stat block note ---------------------------------------------------

std::string featuresText(const dnd::Statblock::Features& f) {
    std::string out;
    for (const auto& [name, desc] : f) out.append(name).append(desc.empty() ? "" : ": ").append(desc).append("\n");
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

void buildForm(Editor& e) {
    e.formOf = e.text;
    e.raw = json::parse(e.text, nullptr, false);
    const auto form = dnd::monsterFormFromJson(e.raw);
    e.formOk = form.has_value();
    if (!e.formOk) return;
    e.form = *form;
    e.traits = featuresText(e.form.traits);
    e.actions = featuresText(e.form.actions);
    e.bonus = featuresText(e.form.bonusActions);
    e.reactions = featuresText(e.form.reactions);
    e.legendary = featuresText(e.form.legendary);
    // As the text boxes read back, so an untouched list counts as unchanged.
    e.form.traits = parseFeatures(e.traits);
    e.form.actions = parseFeatures(e.actions);
    e.form.bonusActions = parseFeatures(e.bonus);
    e.form.reactions = parseFeatures(e.reactions);
    e.form.legendary = parseFeatures(e.legendary);
    e.before = e.form;
    json entry = e.raw;
    entry["source"] = "Draft";
    const auto monsters = dnd::parseBestiary({json{{"monster", json::array({entry})}}.dump()});
    e.cr = dnd::CrInput{};
    if (!monsters.empty()) {
        const dnd::Monster& m = monsters.front();
        e.cr.damagePerRound = dnd::estimateDamagePerRound(m);
        const int hit = dnd::estimateAttackBonus(m), dc = dnd::estimateSaveDc(m);
        e.cr.useSaveDc = hit == 0 && dc > 0;
        e.cr.attackBonus = e.cr.useSaveDc ? dc : std::max(hit, 0);
        e.cr.defenses = !m.immune.empty()   ? dnd::DamageDefenses::Immune
                        : !m.resist.empty() ? dnd::DamageDefenses::Resistant
                                            : dnd::DamageDefenses::None;
    }
}

void DrawCr(Editor& e) {
    const Palette& p = palette();
    dnd::CrInput& in = e.cr;
    in.hitPoints = e.form.hitPoints;
    in.armorClass = e.form.armorClass;
    const float w = ImGui::GetFontSize() * 7;
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("Damage per round", &in.damagePerRound);
    in.damagePerRound = std::clamp(in.damagePerRound, 0, 999);
    ImGui::SameLine();
    ui::HelpMarker("Average damage over three rounds of its best attacks or abilities, with every attack hitting. "
                   "Filled in with an estimate from its actions.");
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
    ImGui::Text("Defensive CR %s", r.defensive.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(%d effective HP, AC %d)", r.effectiveHp, in.armorClass);
    ImGui::Text("Offensive CR %s", r.offensive.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(%d damage, %s%d)", in.damagePerRound, in.useSaveDc ? "DC " : "+", in.attackBonus);
    ImGui::TextColored(p.accent, ICON_FA_SCALE_BALANCED "  Suggested CR %s", r.final.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Use it")) e.form.challenge = r.final;
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(p.textMuted,
                       "Typical at CR %s: AC %d, +%d to hit, save DC %d, proficiency +%d. From the 2014 "
                       "DMG table, used for both editions.",
                       r.final.c_str(), r.expectedAc, r.expectedAttack, r.expectedDc, r.proficiency);
    ImGui::PopTextWrapPos();
}

void DrawMonsterForm(Editor& e) {
    const Palette& p = palette();
    if (e.formOf != e.text) buildForm(e);
    if (!e.formOk) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.warning, "%s",
                           e.raw.is_object() && e.raw.contains("_copy")
                               ? "This monster is a copy of another (\"_copy\"): edit it in the JSON "
                                 "tab."
                               : "The form can't read this JSON yet: fix it in the JSON tab.");
        ImGui::PopTextWrapPos();
        return;
    }
    ImGui::BeginChild("##form", ImVec2(0, 0));
    dnd::Statblock& d = e.form;
    const float field = -FLT_MIN;
    const auto row = [](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(palette().textMuted, "%s", label);
        ImGui::SameLine(ImGui::GetFontSize() * 9);
    };
    row("Name");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##name", &d.name);
    row("Size and type");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##sizetype", "Medium humanoid (elf)", &d.sizeType);
    row("Alignment");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##alignment", "neutral evil", &d.alignment);
    const float narrow = ImGui::GetFontSize() * 6;
    row("AC / HP");
    ImGui::SetNextItemWidth(narrow);
    ImGui::InputInt("##ac", &d.armorClass);
    d.armorClass = std::clamp(d.armorClass, 1, 30);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(narrow);
    ImGui::InputInt("##hp", &d.hitPoints);
    d.hitPoints = std::clamp(d.hitPoints, 1, 9999);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##hd", "hit dice: 6d8 + 18", &d.hitDice);
    row("Speed");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##speed", "30 ft., fly 60 ft. (hover)", &d.speed);
    static const char* const abilities[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    row("Abilities");
    const float column = ImGui::GetCursorPosX();
    for (int i = 0; i < 6; ++i) {
        if (i == 3)
            ImGui::SetCursorPosX(column); // two rows of three
        else if (i)
            ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.2f);
        ImGui::DragInt(abilities[i], &d.stats[static_cast<std::size_t>(i)], 0.2f, 1, 30);
    }
    row("Senses");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##senses", "darkvision 60 ft., passive Perception 13", &d.senses);
    row("Languages");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##languages", &d.languages);
    row("Resistances");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##resist", &d.resistances);
    row("Immunities");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##immune", &d.immunities);
    row("Vulnerabilities");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##vulnerable", &d.vulnerabilities);
    row("Condition immun.");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##conditions", &d.conditionImmunities);
    row("CR");
    ImGui::SetNextItemWidth(narrow);
    ImGui::InputText("##cr", &d.challenge);
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%d XP", dnd::xpForChallenge(d.challenge));
    ImGui::Spacing();
    ui::WrapText(p.textMuted, "One per line: \"Name: description\". Tags like {@hit 4} work.");
    const auto features = [](const char* label, std::string* text) {
        ui::SectionLabel(label);
        ImGui::InputTextMultiline((std::string("##") + label).c_str(), text,
                                  ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4.5f));
    };
    features("Traits", &e.traits);
    features("Actions", &e.actions);
    features("Bonus actions", &e.bonus);
    features("Reactions", &e.reactions);
    features("Legendary actions", &e.legendary);
    ImGui::Spacing();
    ui::SectionLabel("Challenge rating");
    DrawCr(e);
    ImGui::EndChild();
    d.traits = parseFeatures(e.traits);
    d.actions = parseFeatures(e.actions);
    d.bonusActions = parseFeatures(e.bonus);
    d.reactions = parseFeatures(e.reactions);
    d.legendary = parseFeatures(e.legendary);
    // The JSON follows the form.
    std::string text = editorText(dnd::monsterJsonFromForm(e.raw, e.before, d));
    if (text != e.text) {
        e.text = text;
        e.formOf = text;
    }
}

// The stat block note next to the JSON, in the monster folder (where the old monster builder saved).
std::string monsterNotePath(const std::string& name) {
    const std::string folder = LayoutFolder("monster");
    return vaultStore().index().absolutePath((folder.empty() ? "" : folder + "/") + dnd::safeNoteName(name) + ".md");
}

bool ourNote(const std::string& path) {
    const auto text = dnd::readFile(path);
    return text && text->find("dnd-toolbox/monster") != std::string::npos;
}

void writeMonsterNote(const json& entry, const std::string& oldName) {
    const std::string name = entry.value("name", "");
    auto form = dnd::monsterFormFromJson(entry);
    if (!form || name.empty()) return;
    for (auto* list : {&form->traits, &form->actions, &form->bonusActions, &form->reactions, &form->legendary})
        for (auto& f : *list) f.second = dnd::monsterPlainText(f.second);
    const std::string path = monsterNotePath(name);
    if (dnd::fileStamp(path).exists && !ourNote(path)) {
        Toast("Kept your note " + fs::u8path(path).filename().u8string() + ": it isn't a stat block from the workshop",
              ToastKind::Warning);
        return;
    }
    const std::string text =
        "---\ntags:\n  - monster\n  - dnd-toolbox/monster\n---\n# " + name + "\n\n" + dnd::statblockBlock(*form);
    SaveOrToast(path, text, "the stat block note");
    if (!oldName.empty() && !dnd::equalsIgnoreCase(oldName, name)) {
        const std::string old = monsterNotePath(oldName);
        std::error_code ec;
        if (ourNote(old)) fs::remove(fs::u8path(old), ec);
    }
}

void removeMonsterNote(const std::string& name) {
    const std::string path = monsterNotePath(name);
    std::error_code ec;
    if (ourNote(path)) fs::remove(fs::u8path(path), ec);
    vaultStore().refreshSoon();
}

} // namespace MyApp::hb
