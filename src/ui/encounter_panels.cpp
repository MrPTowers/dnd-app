// Encounter page: the panels around the tracker (rewards and the combat summary, the log, the add bar, difficulty, the
// turn banner).

#include "ui/encounter_page_internal.h"

#include "core/ability_scores.h"
#include "core/bestiary.h"
#include "core/campaign.h"
#include "core/dice_roller.h"
#include "core/difficulty.h"
#include "core/effect_table.h"
#include "core/encounter.h"
#include "core/loot.h"
#include "core/note.h"
#include "core/player_view.h"
#include "core/reorganize.h" // detectWorldFolder
#include "core/statblock.h"
#include "core/storage.h"
#include "core/talespire.h"
#include "core/talespire_follow.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/markdown_view.h"
#include "ui/monsters.h"
#include "ui/shortcuts.h"
#include "ui/symbiote.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace MyApp::enc {

// Shown after "End combat" until dismissed.
// Rewards: the XP split and a loot roll at the encounter's level, sent to the loot log on request.
void DrawRewards(EncounterPageState& s, ToolContext& ctx) {
    const Palette& p = palette();
    const dnd::CombatSummary& sum = *s.summary;
    ImGui::Spacing();
    ui::SectionLabel("Rewards");
    static const char* const kinds[] = {"Individual", "Hoard"};
    int kind = s.rewardHoard ? 1 : 0;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    if (ImGui::BeginCombo("##tier", dnd::kCrTiers[static_cast<std::size_t>(s.rewardTier)].label)) {
        for (int i = 0; i < static_cast<int>(std::size(dnd::kCrTiers)); ++i)
            if (ui::Selectable(dnd::kCrTiers[static_cast<std::size_t>(i)].label, i == s.rewardTier)) s.rewardTier = i;
        ImGui::EndCombo();
    }
    ui::Tooltip("Set from the toughest defeated monster");
    ImGui::SameLine();
    if (ui::SegmentedControl("##hoard", kinds, 2, &kind)) s.rewardHoard = kind == 1;
    ImGui::SameLine();
    if (ui::Button(s.rewardTitle.empty() ? ICON_FA_COINS "  Roll loot" : ICON_FA_ROTATE "  Reroll")) {
        s.rewardTitle = RollLootForEncounter(ctx, s.rewardTier, s.rewardHoard, s.rewardLines);
        s.rewardLogged = false;
    }
    ui::Tooltip("Uses the Loot page's settings (tables and multipliers)");
    if (!s.rewardTitle.empty()) {
        ImGui::TextColored(p.accent, "%s", s.rewardTitle.c_str());
        for (const auto& l : s.rewardLines) {
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(l.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    if (!campaigns().active()) {
        ui::WrapText(p.textMuted, "Open a campaign to send rewards to its loot log.");
        return;
    }
    const bool hasSomething = sum.xpTotal > 0 || !s.rewardTitle.empty();
    ImGui::BeginDisabled(!hasSomething || s.rewardLogged);
    if (ui::PrimaryButton(s.rewardLogged ? ICON_FA_CHECK "  Sent to the loot log"
                                         : ICON_FA_SCROLL "  Send to the loot log")) {
        std::vector<std::string> lines;
        if (sum.xpTotal > 0)
            lines.push_back("XP: " + std::to_string(sum.xpTotal) +
                            (sum.pcs > 0 ? " (" + std::to_string(sum.xpEach) + " each for " + std::to_string(sum.pcs) +
                                               " characters)"
                                         : ""));
        lines.insert(lines.end(), s.rewardLines.begin(), s.rewardLines.end());
        const std::string title = s.rewardTitle.empty() ? "Combat XP" : "Combat rewards: " + s.rewardTitle;
        if (AddLootToLog(title, lines)) s.rewardLogged = true;
    }
    ImGui::EndDisabled();
    if (!hasSomething) ui::Tooltip("No XP from this fight and no loot rolled");
}

void DrawCombatSummary(EncounterPageState& s, ToolContext& ctx) {
    if (!s.summary) return;
    const Palette& p = palette();
    const dnd::CombatSummary& sum = *s.summary;
    ui::BeginCard("combat_summary", "Combat over", ICON_FA_FLAG_CHECKERED);
    ImGui::Text("%d %s", sum.rounds, sum.rounds == 1 ? "round" : "rounds");
    ImGui::SameLine(0, 24);
    std::string defeated;
    for (const auto& n : sum.defeated) defeated += (defeated.empty() ? "" : ", ") + n;
    ImGui::TextColored(p.textMuted, "Defeated:");
    ImGui::SameLine();
    ImGui::TextUnformatted(defeated.empty() ? "none" : defeated.c_str());
    ImGui::TextColored(p.accent, ICON_FA_STAR "  %d XP", sum.xpTotal);
    if (sum.pcs > 0) {
        ImGui::SameLine();
        ImGui::Text("= %d each for %d characters", sum.xpEach, sum.pcs);
    }
    ui::Tooltip("XP from defeated monsters");
    std::vector<std::string> lines = {"- Rounds: " + std::to_string(sum.rounds),
                                      "- Defeated: " + (defeated.empty() ? std::string("none") : defeated)};
    if (sum.xpTotal > 0)
        lines.push_back("- XP: " + std::to_string(sum.xpTotal) +
                        (sum.pcs > 0 ? " (" + std::to_string(sum.xpEach) + " each)" : ""));
    if (campaigns().active()) {
        if (ui::Button(ICON_FA_FEATHER_POINTED "  Add to session note")) {
            auto all = CombatSummaryLines(); // party HP, conditions, loot
            all.insert(all.begin(), lines.begin(), lines.end());
            all.erase(std::remove_if(all.begin() + static_cast<std::ptrdiff_t>(lines.size()), all.end(),
                                     [](const std::string& l) {
                                         return l.rfind("- Defeated:", 0) == 0 || l.rfind("- XP:", 0) == 0;
                                     }),
                      all.end());
            AppendToSession("Combat summary", all);
        }
        ImGui::SameLine();
    }
    std::string text;
    for (const auto& l : lines) text += l + "\n";
    ui::CopyButton("copy_summary", text, "Copy the summary");
    ImGui::SameLine();
    if (ui::Button("Dismiss")) s.summary.reset();
    if (s.summary) DrawRewards(s, ctx);
    ui::EndCard();
    ImGui::Spacing();
}

void DrawCombatLog(EncounterPageState& s) {
    if (s.log.empty()) return;
    ImGui::Spacing();
    const std::string header = std::string(ICON_FA_SCROLL "  Combat log (") + std::to_string(s.log.size()) + ")###log";
    if (!ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;
    std::string text;
    for (const auto& l : s.log) text += (l.round > 0 ? "R" + std::to_string(l.round) + "  " : "") + l.text + "\n";
    ui::CopyButton("copy_log", text, "Copy the log");
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_BROOM "  Clear")) s.log.clear();
    const float fs = ImGui::GetFontSize();
    ImGui::BeginChild("##log", ImVec2(0, std::min(fs * 14, fs * 1.6f * static_cast<float>(s.log.size()) + fs)),
                      ImGuiChildFlags_Borders);
    for (const auto& l : s.log) {
        if (l.round > 0) {
            ImGui::TextColored(palette().textMuted, "R%d", l.round);
            ImGui::SameLine(fs * 2.5f);
        }
        ImGui::TextUnformatted(l.text.c_str());
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
}

void DrawAddBar(EncounterPageState& s, ToolContext& ctx) {
    AddForm& f = s.form;
    const float em = ImGui::GetFontSize();
    const float num = em * 4.5f;
    const char* types[] = {ICON_FA_DRAGON " NPC", ICON_FA_USER " PC"};
    const char* addLabel = ICON_FA_PLUS "  Add";
    // One row when the name still gets 8 em beside the numbers, the type and Add; else two rows (narrow or zoomed
    // in): the name, the type and Add, then the four numbers sharing the width.
    const float cell = ImGui::GetStyle().CellPadding.x * 2;
    const float oneRow = em * 8 + num * 4 + ui::SegmentedControlWidth(types, 2) + ui::ButtonWidth(addLabel) + cell * 7;
    const bool twoRows = ImGui::GetContentRegionAvail().x < oneRow;

    bool enter = false;
    const bool hpOk = validHp(f.hp);
    const auto name = [&] {
        ImGui::SetNextItemWidth(-FLT_MIN);
        enter = ImGui::InputTextWithHint("##name", "Goblin, Elara, ...", &f.name, ImGuiInputTextFlags_EnterReturnsTrue);
    };
    const auto numbers = [&] {
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ui::InputInt("##init", &f.initiativeModifier, 0);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (!hpOk) ImGui::PushStyleColor(ImGuiCol_FrameBg, ui::WithAlpha(palette().danger, 0.35f));
        ImGui::InputText("##hp", &f.hp);
        if (!hpOk) ImGui::PopStyleColor();
        ui::Tooltip(hpOk ? "Hit points, or a formula like 7d8+14 rolled for each copy"
                         : "Type a number or a dice formula like 7d8+14");
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ui::InputInt("##ac", &f.armorClass, 0);
        ImGui::TableNextColumn();
        if (!f.isPlayer) {
            ImGui::SetNextItemWidth(-FLT_MIN);
            ui::InputInt("##qty", &f.quantity, 0);
        }
    };
    const auto typeAndAdd = [&] {
        ImGui::TableNextColumn();
        int type = f.isPlayer ? 1 : 0;
        if (ui::SegmentedControl("type", types, 2, &type)) f.isPlayer = type == 1;
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(f.name.empty() || !hpOk);
        if (ui::PrimaryButton(addLabel) || (enter && !f.name.empty() && hpOk)) {
            addFromForm(s, ctx.rng);
            ImGui::SetKeyboardFocusHere(-1);
        }
        ImGui::EndDisabled();
    };
    const auto labelRow = [](std::initializer_list<const char*> labels) {
        ImGui::TableNextRow();
        for (const char* label : labels) {
            ImGui::TableNextColumn();
            ui::SectionLabel(label);
        }
        ImGui::TableNextRow();
    };
    const char* qtyLabel = f.isPlayer ? "" : "Quantity";
    if (!twoRows) {
        if (!ImGui::BeginTable("##addbar", 7, ImGuiTableFlags_SizingFixedFit)) return;
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        for (int i = 0; i < 4; ++i) ImGui::TableSetupColumn("num", ImGuiTableColumnFlags_WidthFixed, num);
        ImGui::TableSetupColumn("pc", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("add", ImGuiTableColumnFlags_WidthFixed);
        labelRow({"Name", "Init mod", "HP", "AC", qtyLabel, "Type", ""});
        ImGui::TableNextColumn();
        name();
        numbers();
        typeAndAdd();
        ImGui::EndTable();
    } else {
        if (ImGui::BeginTable("##addbar_name", 3, ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("pc", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("add", ImGuiTableColumnFlags_WidthFixed);
            labelRow({"Name", "Type", ""});
            ImGui::TableNextColumn();
            name();
            typeAndAdd();
            ImGui::EndTable();
        }
        if (ImGui::BeginTable("##addbar_numbers", 4, ImGuiTableFlags_SizingStretchSame)) {
            labelRow({"Init mod", "HP", "AC", qtyLabel});
            numbers();
            ImGui::EndTable();
        }
    }
    f.armorClass = std::max(0, f.armorClass);
    f.quantity = std::clamp(f.quantity, 1, 20);
    // A requested open waits a couple of frames: windows created on the first frames take
    // focus, which would close the popup again.
    bool openNow = false;
    if (s.openPicker > 0) {
        --s.openPicker;
        openNow = s.openPicker == 0;
    }
    if (ImGui::SmallButton(ICON_FA_DRAGON "  Add monster...") || openNow) ImGui::OpenPopup("add_monster");
    ui::Tooltip("Monsters from the 5etools bestiary or your vault's stat block notes, with AC, HP and initiative "
                "filled in");
    DrawAddMonsterPopup(s, ctx);
    if (campaigns().active()) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_LAYER_GROUP "  Add from template..."));
        if (ImGui::SmallButton(ICON_FA_LAYER_GROUP "  Add from template...")) ImGui::OpenPopup("add_template");
        ui::Tooltip("Encounter templates saved in this campaign");
        DrawTemplatePopup(s, ctx);
    }
    const char* setupsLabel = ICON_FA_CHESS_ROOK "  Setups...";
    ui::FlowSameLine(ui::ButtonWidth(setupsLabel));
    if (ImGui::SmallButton(setupsLabel)) OpenEncounterSetups();
    ui::Tooltip("Encounters planned ahead, in this campaign or the world: check their difficulty, then run them");
}

// Encounter difficulty from the campaign party (or a manual party) and the monsters' XP.
void DrawDifficulty(EncounterPageState& s) {
    const Palette& p = palette();
    const dnd::Encounter& e = s.encounter;
    const int edition = settings().rulesEdition;
    std::vector<int> levels;
    const CampaignStore& camp = campaigns();
    const bool campaignParty = camp.active() && !camp.party.empty();
    if (campaignParty)
        for (const auto& m : camp.party) levels.push_back(m.level);
    else
        levels.assign(static_cast<std::size_t>(s.manualPartySize), s.manualPartyLevel);
    std::vector<int> xp;
    int unknown = 0;
    for (const auto& c : e.combatants()) {
        if (c.isPlayer || c.isLair) continue;
        xp.push_back(c.xp);
        if (c.xp == 0) ++unknown;
    }
    const auto r = dnd::rateEncounter(levels, xp, edition);
    const auto names = dnd::difficultyNames(edition);

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, ICON_FA_SCALE_BALANCED "  Difficulty");
    ImGui::SameLine();
    DifficultyChip(r, edition);
    ImGui::SameLine(0, 16);
    if (edition == 2024 || r.multiplier == 1.0)
        ImGui::Text("%d XP", r.adjustedXp);
    else
        ImGui::Text("%d XP  (%d x %.1f)", r.adjustedXp, r.totalXp, r.multiplier);
    if (unknown > 0) {
        ImGui::SameLine();
        ImGui::TextColored(p.warning, ICON_FA_CIRCLE_EXCLAMATION);
        ui::Tooltip((std::to_string(unknown) + (unknown == 1 ? " monster has" : " monsters have") +
                     " no XP: add it from the bestiary or set XP in its row menu (Edit)")
                        .c_str());
    }
    ImGui::SameLine(0, 16);
    ImGui::TextColored(p.textMuted, "%s rules", edition == 2024 ? "2024" : "2014");
    std::string party;
    if (campaignParty) {
        party = std::to_string(levels.size()) + " PCs from " + camp.campaign->name();
    } else {
        party = std::to_string(s.manualPartySize) + " PCs at level " + std::to_string(s.manualPartyLevel);
    }
    const std::string partyLabel = std::string(ICON_FA_USERS "  ") + party + "###party";
    // On the same line when it fits, else under the rest (#479).
    ui::FlowSameLine(ImGui::CalcTextSize(partyLabel.c_str(), nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2 +
                     16.0f);
    if (ImGui::SmallButton(partyLabel.c_str())) ImGui::OpenPopup("party_popup");
    if (ImGui::BeginPopup("party_popup")) {
        if (campaignParty) {
            for (const auto& m : camp.party) ImGui::Text("%s - level %d", m.name.c_str(), m.level);
            ui::WrapText(p.textMuted, "Levels come from the campaign party (Campaign page).");
        } else {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ui::InputInt("Characters", &s.manualPartySize);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ui::InputInt("Level", &s.manualPartyLevel);
            s.manualPartySize = std::clamp(s.manualPartySize, 1, 12);
            s.manualPartyLevel = std::clamp(s.manualPartyLevel, 1, 20);
            ui::WrapText(p.textMuted, "Open a campaign with a party to use its levels.");
        }
        ImGui::EndPopup();
    }

    // Meter: thresholds as tick marks, the encounter's XP as the fill.
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = ImGui::GetFontSize() * 0.45f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, height + ImGui::GetFontSize() * 1.3f));
    if (r.thresholds.empty() || r.thresholds.back() <= 0) return;
    const float maxXp = static_cast<float>(r.thresholds.back()) * 1.25f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto xAt = [&](float value) { return origin.x + width * std::min(value / maxXp, 1.0f); };
    dl->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height),
                      ImGui::GetColorU32(ui::WithAlpha(p.border, 0.6f)), height);
    dl->AddRectFilled(origin, ImVec2(xAt(static_cast<float>(r.adjustedXp)), origin.y + height),
                      DifficultyColorU32(r.rating, edition), height);
    for (int t = 0; t < static_cast<int>(names.size()); ++t) {
        const float x = xAt(static_cast<float>(r.thresholds[static_cast<std::size_t>(t)]));
        dl->AddLine(ImVec2(x, origin.y - 2), ImVec2(x, origin.y + height + 2), ImGui::GetColorU32(p.text), 1.5f);
        const std::string label =
            names[static_cast<std::size_t>(t)] + " " + std::to_string(r.thresholds[static_cast<std::size_t>(t)]);
        const float w = ImGui::CalcTextSize(label.c_str()).x;
        dl->AddText(ImVec2(std::clamp(x - w * 0.5f, origin.x, origin.x + width - w), origin.y + height + 3),
                    r.rating == t ? DifficultyColorU32(t, edition) : ImGui::GetColorU32(p.textMuted), label.c_str());
    }
}

void DrawTurnBanner(EncounterPageState& s, ToolContext& ctx) {
    dnd::Encounter& e = s.encounter;
    const Palette& p = palette();
    const bool empty = e.combatants().empty();

    if (!e.started()) {
        ui::WrapText(p.textMuted, empty ? "Add combatants above, roll initiative, then start combat."
                                        : "Roll initiative (or type it in), then start combat.");
        ImGui::BeginDisabled(empty);
        if (ui::Button(ICON_FA_DICE_D20 "  Roll initiative (all)")) e.rollInitiative(ctx.rng, true);
        ui::Tooltip("Rolls d20 + modifier for everyone and sorts");
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_DICE_D20 "  Roll for NPCs only"));
        if (ui::Button(ICON_FA_DICE_D20 "  Roll for NPCs only")) e.rollInitiative(ctx.rng, false);
        ui::Tooltip("Keep the players' own rolls");
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_PLAY "  Start combat"));
        if (ui::PrimaryButton(ICON_FA_PLAY "  Start combat")) {
            e.sortByInitiative();
            e.start();
            s.summary.reset();
            logEvent(s, "Combat starts");
            logTurn(s);
        }
        ImGui::EndDisabled();
        return;
    }

    const dnd::Combatant& active = e.combatants()[static_cast<std::size_t>(e.activeIndex())];
    // Next combatant who can act, for the "up next" hint.
    std::string upNext;
    const int n = static_cast<int>(e.combatants().size());
    for (int step = 1; step <= n; ++step) {
        const auto& c = e.combatants()[static_cast<std::size_t>((e.activeIndex() + step) % n)];
        if (!c.isDefeated()) {
            upNext = c.name;
            break;
        }
    }

    ImGui::BeginGroup();
    ui::SectionLabel(("Round " + std::to_string(e.round())).c_str());
    {
        ScopedFont font(fonts().heading, 1.9f);
        ImGui::TextColored(p.accent, active.isPlayer ? ICON_FA_USER : ICON_FA_DRAGON);
        ImGui::SameLine();
        ImGui::TextUnformatted(active.name.c_str());
    }
    ImGui::TextColored(p.textMuted, "Up next: %s", upNext.c_str());
    ImGui::EndGroup();

    const float bw = ImGui::GetFontSize() * 7.5f;
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - bw * 3 - ImGui::GetStyle().ItemSpacing.x * 2 +
                    ImGui::GetCursorPosX() - ImGui::GetStyle().WindowPadding.x + 16.0f);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.8f));
    if (ui::Button(ICON_FA_BACKWARD "  Previous", ImVec2(bw, 0))) e.previousTurn();
    ui::Tooltip(ShortcutLabel("encounter.previous").c_str());
    ImGui::SameLine();
    if (ui::PrimaryButton("Next turn  " ICON_FA_FORWARD, ImVec2(bw, 0))) advanceTurn(s);
    ui::Tooltip(ShortcutLabel("encounter.next").c_str());
    ImGui::SameLine();
    if (ui::DangerButton(ICON_FA_FLAG_CHECKERED "  End combat", ImVec2(bw, 0)))
        ui::RequestConfirm(
            "End combat?", "Initiative order and HP are kept; the round counter resets.", "End combat", [&s] {
                PushHistory("encounter", ICON_FA_KHANDA, "Encounter",
                            "Combat ended after " + std::to_string(s.encounter.round()) + " rounds");
                s.summary = dnd::summarizeCombat(s.encounter, static_cast<int>(campaigns().party.size()));
                s.rewardTier = dnd::crTierFor(dnd::challengeForXp(s.summary->topXp));
                s.rewardHoard = false;
                s.rewardTitle.clear();
                s.rewardLines.clear();
                s.rewardLogged = false;
                logEvent(s, "Combat ends after " + std::to_string(s.encounter.round()) + " rounds");
                s.encounter.end();
            });
    ImGui::EndGroup();
}

} // namespace MyApp::enc
