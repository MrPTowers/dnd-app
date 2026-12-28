// Dice roller page: any Dice Roller-style formula, quick dice, advantage, GM (hidden)
// rolls, per-die breakdown, statistics, macros (app-wide and per campaign), table rolls
// from vault notes, and a roll log.

#include "core/clock.h"
#include "core/dice_roller.h"
#include "core/macros.h"
#include "core/note.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct LogEntry {
    std::string time;
    std::string label; // macro name or formula
    std::string text;  // breakdown or table result
    int total = 0;
    bool hidden = false;
    bool critical = false, fumble = false;
};

struct DicePageState {
    bool initialized = false;
    std::string expression = "1d20";
    int advantage = 0; // 0 normal, 1 advantage, 2 disadvantage
    bool hidden = false;
    int quickCount = 1;
    int quickModifier = 0;
    std::string label; // macro name of the last roll ("" for typed formulas)
    std::optional<dnd::DiceRollResult> result;
    std::optional<dnd::TableRoll> table; // last table roll
    std::string tableSource;
    std::string error;
    std::deque<LogEntry> log;
    // Statistics for the formula in the box (recomputed when it changes)
    std::string statsFor;
    std::optional<dnd::DiceDistribution> stats;
    // Macros
    std::vector<dnd::DiceMacro> appMacros;
    std::vector<dnd::DiceMacro> campaignMacros;
    int campaignMacrosFor = -1;
    std::string macroName, macroFormula;
    int macroScope = 0; // 0 app, 1 campaign
};

DicePageState& state() {
    static DicePageState s;
    if (!s.initialized) {
        s.initialized = true;
        s.appMacros = dnd::loadMacroFile(dnd::userFile("dice_macros.txt"));
    }
    return s;
}

void pushLog(DicePageState& s, LogEntry entry) {
    s.log.push_front(std::move(entry));
    if (s.log.size() > 100) s.log.pop_back();
}

// "[[Random Encounters#Forest]]" -> roll on that note's table.
void rollTable(DicePageState& s, const std::string& link, const std::string& label) {
    const auto links = dnd::parseWikiLinks(link);
    if (links.empty()) {
        s.error = "write a note link like [[Random Encounters]] or [[Random Encounters#Forest]]";
        return;
    }
    VaultStore& vault = vaultStore();
    if (!vault.ready()) {
        s.error = "connect your Obsidian vault to roll on note tables";
        return;
    }
    const auto* note = vault.index().resolve(links[0].target);
    if (!note) {
        s.error = "no note called \"" + links[0].target + "\"";
        return;
    }
    static dnd::Rng tableRng;
    const auto text = vault.index().text(note->path).value_or("");
    const auto roll = dnd::rollOnTable(dnd::Note::parse(text).body, links[0].heading, tableRng);
    if (!roll) {
        s.error = "no table or list found in " + note->title + (links[0].heading.empty() ? "" : "#" + links[0].heading);
        return;
    }
    s.error.clear();
    s.result.reset();
    s.table = roll;
    s.tableSource = note->title + (links[0].heading.empty() ? "" : " > " + links[0].heading);
    s.label = label;
    const std::string line =
        s.tableSource + ": " + roll->result + " (" + roll->die + " " + std::to_string(roll->roll) + ")";
    pushLog(s, {dnd::localTimeText("%H:%M"), label.empty() ? s.tableSource : label, line, roll->roll, s.hidden});
    PushHistory("dice", ICON_FA_TABLE_LIST, "Table", line, s.hidden);
}

void roll(ToolContext& ctx, DicePageState& s, const std::string& formula, const std::string& label = "",
          RollTarget target = RollTarget::Default) {
    const std::string trimmed = dnd::trim(formula);
    if (trimmed.rfind("[[", 0) == 0) {
        rollTable(s, trimmed, label);
        return;
    }
    const int mode = s.advantage == 1 ? 1 : s.advantage == 2 ? -1 : 0;
    const std::string effective = dnd::applyAdvantage(trimmed, mode);
    std::string error;
    const auto expr = dnd::DiceExpression::parse(effective, &error);
    if (!expr) {
        s.error = error;
        return;
    }
    s.error.clear();
    // Hidden (GM-only) rolls never go to TaleSpire, where the players would see them.
    if (!s.hidden && RollsGoToTaleSpire(target) && SendRollToTaleSpire(label, effective, "dice")) return;
    s.table.reset();
    s.result = expr->roll(ctx.rng);
    s.label = label;
    const std::string name = label.empty() ? effective : label + " (" + effective + ")";
    pushLog(s, {dnd::localTimeText("%H:%M"), label.empty() ? effective : label, s.result->breakdown, s.result->total,
                s.hidden, s.result->critical, s.result->fumble});
    std::string history = name + ": " + std::to_string(s.result->total);
    if (s.result->critical) history += " (natural 20)";
    if (s.result->fumble) history += " (natural 1)";
    PushHistory("dice", ICON_FA_DICE, "Dice", history, s.hidden);
}

// ---- Drawing helpers ---------------------------------------------------------------------------

void DieTile(const dnd::DieRoll& d, float size) {
    const Palette& p = palette();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(size, size));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool faded = !d.kept || d.discarded;
    ImVec4 border = ui::WithAlpha(p.border, faded ? 0.4f : 0.9f);
    if (d.success) border = p.success;
    if (d.exploded) border = p.accent;
    dl->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size),
                      ImGui::GetColorU32(ui::WithAlpha(p.surfaceRaised, faded ? 0.4f : 1.0f)), 6.0f);
    dl->AddRect(pos, ImVec2(pos.x + size, pos.y + size), ImGui::GetColorU32(border), 6.0f, 0,
                d.success || d.exploded ? 2.0f : 1.0f);
    ImVec4 color = p.text;
    if (d.natMax && d.sides > 1) color = p.success;
    if (d.natMin && d.sides > 1) color = p.danger;
    if (faded) color = ui::WithAlpha(p.textMuted, 0.7f);
    const std::string text = d.sides == 0 ? (d.value > 0 ? "+" : d.value < 0 ? "-" : "0") : std::to_string(d.value);
    ImGui::PushFont(fonts().heading, ImGui::GetStyle().FontSizeBase * 1.25f);
    const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
    dl->AddText(ImVec2(pos.x + (size - ts.x) * 0.5f, pos.y + (size - ts.y) * 0.5f), ImGui::GetColorU32(color),
                text.c_str());
    ImGui::PopFont();
    if (faded) // strike through dropped / rerolled dice
        dl->AddLine(ImVec2(pos.x + 6, pos.y + size - 6), ImVec2(pos.x + size - 6, pos.y + 6), ImGui::GetColorU32(color),
                    1.5f);
    if (d.exploded)
        dl->AddText(ImVec2(pos.x + size - ImGui::GetFontSize() * 0.75f, pos.y + 1), ImGui::GetColorU32(p.accent),
                    ICON_FA_FIRE);
    // Never color alone (#409): a star on a die's highest face, a skull on a 1, a check on a success.
    const char* mark = faded || d.sides <= 1 ? (d.success ? ICON_FA_CHECK : nullptr)
                       : d.natMax            ? ICON_FA_STAR
                       : d.natMin            ? ICON_FA_SKULL
                       : d.success           ? ICON_FA_CHECK
                                             : nullptr;
    if (mark) {
        const float markSize = ImGui::GetFontSize() * 0.7f;
        dl->AddText(ImGui::GetFont(), markSize, ImVec2(pos.x + 3, pos.y + 2),
                    ImGui::GetColorU32(d.natMin && !d.success ? p.danger
                                       : d.success            ? p.success
                                                              : color),
                    mark);
    }
    if (ImGui::IsItemHovered()) {
        std::string tip = d.sides == 0 ? "Fudge die" : "d" + std::to_string(d.sides);
        if (d.discarded)
            tip += ", rerolled";
        else if (!d.kept)
            tip += ", dropped";
        if (d.exploded) tip += ", exploded";
        if (d.success) tip += ", success";
        ui::ShowTooltip(tip.c_str());
    }
}

void DrawRollControls(ToolContext& ctx, DicePageState& s) {
    const Palette& p = palette();
    const float other = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 7 - other);
    const bool enter = ImGui::InputTextWithHint("##formula", "e.g. 4d6kh3, 1d20+5, 8d6, 6d6>4, [[Random Encounters]]",
                                                &s.expression, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ui::PrimaryButton(RollsGoToTaleSpire() ? ICON_FA_DICE "  Roll in TaleSpire" : ICON_FA_DICE "  Roll",
                          ImVec2(ImGui::GetContentRegionAvail().x - other, 0)) ||
        enter)
        roll(ctx, s, s.expression);
    ImGui::SameLine();
    if (ui::IconOnlyButton(RollsGoToTaleSpire() ? ICON_FA_DESKTOP : ICON_FA_DICE_D20, "##other_target"))
        roll(ctx, s, s.expression, "", OtherRollTarget());
    ui::Tooltip(RollsGoToTaleSpire() ? "Roll in the app instead (just this once)"
                                     : "Roll in TaleSpire instead (just this once): the dice land in the TaleSpire "
                                       "tray for everyone to see");

    const char* modes[] = {"Normal", ICON_FA_ARROW_UP "  Advantage", ICON_FA_ARROW_DOWN "  Disadvantage"};
    ui::SegmentedControl("adv", modes, 3, &s.advantage);
    ui::Tooltip("Turns the first d20 into 2d20kh1 / 2d20kl1");
    ui::FlowSameLine(ui::CheckboxWidth(ICON_FA_EYE_SLASH "  GM roll"), 24);
    ImGui::Checkbox(ICON_FA_EYE_SLASH "  GM roll", &s.hidden);
    ui::Tooltip("Hidden roll: kept off the players' roll feed and out of TaleSpire");
    ImGui::SameLine(0, 24);
    ui::HelpMarker("2d6+3   d20   d%   4dF   (1d8+2)*2\n"
                   "4d6kh3 keep highest 3   2d20kl1 keep lowest   4d6dl1 drop lowest\n"
                   "1d6! explode on max   1d10!>8 explode on 9+   1d6!! compound\n"
                   "2d6r1 reroll 1s   2d6ro1 reroll 1s once   4d6u unique\n"
                   "6d6>4 count dice above 4   5d10>=8   3d6<3   4d6=6\n"
                   "[[Note]] or [[Note#Heading]] rolls on the note's first table or list");

    ImGui::Spacing();
    ui::SectionLabel("Quick dice");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ui::InputInt("##qcount", &s.quickCount);
    s.quickCount = std::clamp(s.quickCount, 1, 100);
    ui::Tooltip("How many dice");
    // Same line if `width` still fits, else wrap.
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    auto flow = [right](float width, float spacing = -1.0f) {
        ImGui::SameLine(0, spacing);
        if (ImGui::GetCursorScreenPos().x + width > right) ImGui::NewLine();
    };
    static const int sides[] = {4, 6, 8, 10, 12, 20, 100};
    for (int side : sides) {
        flow(ImGui::GetFontSize() * 3.2f);
        const std::string label = "d" + std::to_string(side);
        if (ui::Button(label.c_str(), ImVec2(ImGui::GetFontSize() * 3.2f, 0))) {
            s.expression = std::to_string(s.quickCount) + "d" + std::to_string(side);
            if (s.quickModifier) s.expression += (s.quickModifier > 0 ? "+" : "") + std::to_string(s.quickModifier);
            roll(ctx, s, s.expression);
        }
    }
    flow(ImGui::CalcTextSize("mod").x + ImGui::GetFontSize() * 8, 16);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "mod");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ui::InputInt("##qmod", &s.quickModifier);
    s.quickModifier = std::clamp(s.quickModifier, -100, 100);
    if (!s.error.empty()) ImGui::TextColored(p.danger, ICON_FA_TRIANGLE_EXCLAMATION "  %s", s.error.c_str());
}

void DrawResult(DicePageState& s) {
    const Palette& p = palette();
    if (s.table) {
        ui::SectionLabel(("Table: " + s.tableSource).c_str());
        {
            ScopedFont font(fonts().heading, 1.4f);
            ImGui::TextWrapped("%s", s.table->result.c_str());
        }
        ImGui::TextColored(p.textMuted, "%s %d of %d options", s.table->die.c_str(), s.table->roll, s.table->options);
        ImGui::SameLine();
        ui::CopyButton("copy_table", s.tableSource + ": " + s.table->result);
        ImGui::SameLine();
        if (campaigns().active() && ui::IconButton(ICON_FA_FEATHER_POINTED, "Add to today's session note"))
            AppendToSession("Table roll", {"- " + s.tableSource + ": " + s.table->result});
        return;
    }
    if (!s.result) {
        ui::EmptyState(ICON_FA_DICE_D20, "Type a formula or pick a quick die.");
        return;
    }
    const auto& r = *s.result;
    ui::SectionLabel(s.label.empty() ? r.expression.c_str() : (s.label + "  -  " + r.expression).c_str());
    const ImVec4 color = r.critical ? p.success : r.fumble ? p.danger : p.accent;
    ui::BigResult("dice_total", r.total, nullptr, 3.4f, &color);
    if (r.critical || r.fumble) {
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetFontSize() * 1.5f);
        ui::Chip(r.critical ? ICON_FA_STAR " Critical! Natural 20" : ICON_FA_SKULL " Natural 1", color);
    }
    const float tile = ImGui::GetFontSize() * 2.3f;
    for (std::size_t t = 0; t < r.terms.size(); ++t) {
        const auto& term = r.terms[t];
        ImGui::PushID(static_cast<int>(t));
        ImGui::TextColored(p.textMuted, "%s%s", term.notation.c_str(),
                           term.countsSuccesses ? ("  -  " + std::to_string(term.value) + " successes").c_str()
                                                : ("  =  " + std::to_string(term.value)).c_str());
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        for (std::size_t i = 0; i < term.dice.size() && i < 200; ++i) {
            if (i > 0) {
                ImGui::SameLine(0, 4);
                if (ImGui::GetCursorScreenPos().x + tile > right) ImGui::NewLine();
            }
            ImGui::PushID(static_cast<int>(i));
            DieTile(term.dice[i], tile);
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(p.textMuted, "%s", r.breakdown.c_str());
    ImGui::PopTextWrapPos();
    const std::string copy = (s.label.empty() ? "" : s.label + ": ") + r.breakdown;
    ui::CopyButton("copy_roll", copy, "Copy the result");
    ImGui::SameLine();
    if (campaigns().active() && ui::IconButton(ICON_FA_FEATHER_POINTED, "Add to today's session note"))
        AppendToSession("Dice", {"- " + copy});
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_FLOPPY_DISK, "Save this formula as a macro")) {
        s.macroFormula = r.expression;
        s.macroName = s.label;
        ImGui::OpenPopup("save_macro_quick");
    }
    if (ImGui::BeginPopup("save_macro_quick")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        ImGui::InputTextWithHint("##qname", "Macro name, e.g. Fireball", &s.macroName);
        ImGui::BeginDisabled(dnd::trim(s.macroName).empty());
        if (ui::PrimaryButton("Save")) {
            s.appMacros.push_back({dnd::trim(s.macroName), s.macroFormula});
            dnd::saveMacroFile(dnd::userFile("dice_macros.txt"), s.appMacros);
            Toast("Saved macro " + dnd::trim(s.macroName), ToastKind::Success);
            s.macroName.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
}

void DrawStats(DicePageState& s) {
    const Palette& p = palette();
    const std::string formula = dnd::trim(s.expression);
    const int mode = s.advantage == 1 ? 1 : s.advantage == 2 ? -1 : 0;
    const std::string effective = dnd::applyAdvantage(formula, mode);
    if (effective != s.statsFor) {
        s.statsFor = effective;
        s.stats.reset();
        if (formula.rfind("[[", 0) != 0)
            if (const auto expr = dnd::DiceExpression::parse(effective)) s.stats = expr->distribution(100000);
    }
    if (!s.stats) {
        ImGui::TextColored(p.textMuted, "Statistics appear for a valid formula.");
        return;
    }
    const auto& d = *s.stats;
    ImGui::Text("Min %d    Max %d    Average %.2f", d.min, d.max, d.mean);
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, d.exact ? "  (exact)" : "  (estimated from 100,000 rolls)");
    // Bar chart (at most ~120 bars; wide ranges are bucketed).
    const int range = d.max - d.min + 1;
    const int bucket = std::max(1, (range + 119) / 120);
    std::vector<double> bars(static_cast<std::size_t>((range + bucket - 1) / bucket), 0.0);
    for (const auto& [v, prob] : d.probabilities) bars[static_cast<std::size_t>((v - d.min) / bucket)] += prob;
    const double peak = *std::max_element(bars.begin(), bars.end());
    const float height = ImGui::GetFontSize() * 6;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::Dummy(ImVec2(width, height + ImGui::GetFontSize() * 1.4f));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float barW = width / static_cast<float>(bars.size());
    const int last = s.result && s.result->expression == effective ? s.result->total : d.min - 1;
    int hovered = -1;
    for (std::size_t i = 0; i < bars.size(); ++i) {
        const float h = peak > 0 ? static_cast<float>(bars[i] / peak) * height : 0.0f;
        const float x0 = origin.x + barW * static_cast<float>(i);
        const int lo = d.min + static_cast<int>(i) * bucket;
        const bool isLast = last >= lo && last < lo + bucket;
        const ImVec2 a(x0 + 1, origin.y + height - h), b(x0 + std::max(barW - 1.0f, 1.0f), origin.y + height);
        dl->AddRectFilled(a, b, ImGui::GetColorU32(isLast ? p.accent : ui::WithAlpha(p.info, 0.6f)), 2.0f);
        if (ImGui::IsMouseHoveringRect(ImVec2(x0, origin.y), ImVec2(x0 + barW, origin.y + height)))
            hovered = static_cast<int>(i);
    }
    // Axis labels: min, mean, max.
    const float labelY = origin.y + height + 2;
    dl->AddText(ImVec2(origin.x, labelY), ImGui::GetColorU32(p.textMuted), std::to_string(d.min).c_str());
    const std::string maxText = std::to_string(d.max);
    dl->AddText(ImVec2(origin.x + width - ImGui::CalcTextSize(maxText.c_str()).x, labelY),
                ImGui::GetColorU32(p.textMuted), maxText.c_str());
    if (hovered >= 0) {
        const int lo = d.min + hovered * bucket, hi = std::min(d.max, lo + bucket - 1);
        double atLeast = 0;
        for (const auto& [v, prob] : d.probabilities)
            if (v >= lo) atLeast += prob;
        char tip[128];
        if (lo == hi)
            std::snprintf(tip, sizeof(tip), "%d: %.2f%%\n%d or more: %.2f%%", lo,
                          bars[static_cast<std::size_t>(hovered)] * 100, lo, atLeast * 100);
        else
            std::snprintf(tip, sizeof(tip), "%d-%d: %.2f%%", lo, hi, bars[static_cast<std::size_t>(hovered)] * 100);
        ui::ShowTooltip(tip);
    }
}

void DrawMacroList(ToolContext& ctx, DicePageState& s, std::vector<dnd::DiceMacro>& macros, bool campaign) {
    const Palette& p = palette();
    int remove = -1;
    for (int i = 0; i < static_cast<int>(macros.size()); ++i) {
        const auto& m = macros[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        if (ui::Button((ICON_FA_DICE "  " + m.name).c_str())) {
            s.expression = m.formula;
            roll(ctx, s, m.formula, m.name);
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%s", m.formula.c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetFrameHeight());
        if (ui::IconButton(ICON_FA_TRASH, "Delete this macro")) remove = i;
        ImGui::PopID();
    }
    if (remove >= 0) {
        UndoableDelete undo("Deleted the macro " + macros[static_cast<std::size_t>(remove)].name); // #455
        macros.erase(macros.begin() + remove);
        if (campaign)
            campaigns().campaign->saveMacros(macros);
        else
            dnd::saveMacroFile(dnd::userFile("dice_macros.txt"), macros);
    }
    if (macros.empty()) ImGui::TextColored(p.textMuted, campaign ? "No campaign macros yet." : "No macros yet.");
}

void DrawMacros(ToolContext& ctx, DicePageState& s) {
    CampaignStore& camp = campaigns();
    if (camp.active() && s.campaignMacrosFor != camp.generation) {
        s.campaignMacros = camp.campaign->loadMacros();
        s.campaignMacrosFor = camp.generation;
    }
    ui::SectionLabel("App macros");
    DrawMacroList(ctx, s, s.appMacros, false);
    if (camp.active()) {
        ImGui::Spacing();
        ui::SectionLabel((camp.campaign->name() + " macros (Dice Macros.md)").c_str());
        DrawMacroList(ctx, s, s.campaignMacros, true);
    }
    ImGui::Spacing();
    ui::SectionLabel("New macro");
    // One row when the card is wide enough, else it wraps.
    const float em = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(std::min(em * 10, ImGui::GetContentRegionAvail().x));
    ImGui::InputTextWithHint("##mname", "Name", &s.macroName);
    ui::FlowSameLine(em * 9);
    ImGui::SetNextItemWidth(std::min(em * 9, ImGui::GetContentRegionAvail().x));
    ImGui::InputTextWithHint("##mformula", "Formula", &s.macroFormula);
    if (camp.active()) {
        const char* scopes[] = {"App", "Campaign"};
        ui::FlowSameLine(ui::SegmentedControlWidth(scopes, 2));
        ui::SegmentedControl("scope", scopes, 2, &s.macroScope);
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_PLUS "  Add"));
    std::string error;
    const bool valid =
        dnd::trim(s.macroFormula).rfind("[[", 0) == 0 || dnd::DiceExpression::parse(s.macroFormula, &error);
    ImGui::BeginDisabled(dnd::trim(s.macroName).empty() || !valid);
    if (ui::Button(ICON_FA_PLUS "  Add")) {
        const dnd::DiceMacro m{dnd::trim(s.macroName), dnd::trim(s.macroFormula)};
        if (s.macroScope == 1 && camp.active()) {
            s.campaignMacros.push_back(m);
            camp.campaign->saveMacros(s.campaignMacros);
            vaultStore().refreshSoon();
        } else {
            s.appMacros.push_back(m);
            dnd::saveMacroFile(dnd::userFile("dice_macros.txt"), s.appMacros);
        }
        s.macroName.clear();
        s.macroFormula.clear();
    }
    ImGui::EndDisabled();
    if (!dnd::trim(s.macroFormula).empty() && !valid) ImGui::TextColored(palette().danger, "%s", error.c_str());
}

void DrawLog(DicePageState& s) {
    const Palette& p = palette();
    if (s.log.empty()) {
        ImGui::TextColored(p.textMuted, "Rolls from this page appear here.");
        return;
    }
    if (ImGui::SmallButton(ICON_FA_BROOM "  Clear")) s.log.clear();
    for (std::size_t i = 0; i < s.log.size(); ++i) {
        const auto& e = s.log[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(p.textMuted, "%s", e.time.c_str());
        ImGui::SameLine();
        if (e.hidden) {
            ImGui::TextColored(p.textMuted, ICON_FA_EYE_SLASH);
            ImGui::SameLine();
        }
        const ImVec4 color = e.critical ? p.success : e.fumble ? p.danger : p.accent;
        ImGui::TextColored(color, "%d%s", e.total,
                           e.critical ? " " ICON_FA_STAR
                           : e.fumble ? " " ICON_FA_SKULL
                                      : ""); // not by color alone (#409)
        if (e.critical || e.fumble) ui::Tooltip(e.critical ? "Natural 20" : "Natural 1");
        ImGui::SameLine();
        ImGui::TextUnformatted(e.label.c_str());
        ui::Tooltip(e.text.c_str());
        ImGui::PopID();
    }
}

} // namespace

void DrawDicePage(ToolContext& ctx) {
    DicePageState& s = state();
    ui::BeginCard("roll");
    DrawRollControls(ctx, s);
    ui::EndCard();
    ImGui::Spacing();

    const float avail = ImGui::GetContentRegionAvail().x;
    const bool twoColumns = avail > ImGui::GetFontSize() * 48;
    const float left = twoColumns ? (avail - ImGui::GetStyle().ItemSpacing.x) * 0.58f : avail;
    ImGui::BeginChild("##dice_left", ImVec2(left, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("result");
    DrawResult(s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("stats", "Statistics", ICON_FA_CHART_BAR);
    DrawStats(s);
    ui::EndCard();
    ImGui::EndChild();
    if (twoColumns) ImGui::SameLine();
    ImGui::BeginChild("##dice_right", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("macros", "Macros", ICON_FA_BOOKMARK);
    DrawMacros(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("log", "Roll log", ICON_FA_CLOCK_ROTATE_LEFT);
    DrawLog(s);
    ui::EndCard();
    ImGui::EndChild();
}

void QuickRollFormula(ToolContext& ctx, const std::string& formula) {
    DicePageState& s = state();
    roll(ctx, s, formula);
}

// Sample rolls for --demo screenshots.
void DemoDice(ToolContext& ctx) {
    DicePageState& s = state();
    if (s.appMacros.empty()) s.appMacros = {{"Fireball", "8d6"}, {"Ability scores", "4d6kh3"}};
    roll(ctx, s, "1d20+5");
    roll(ctx, s, "8d6", "Fireball");
    s.expression = "4d6kh3";
    roll(ctx, s, s.expression);
}

} // namespace MyApp
