#include "core/encounter.h"
#include "ui/tools.h"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <string>

namespace MyApp {

namespace {
struct NewCombatantForm {
    std::string name;
    int initiativeModifier = 0;
    int hp = 10;
    int armorClass = 12;
    int quantity = 1;
    bool isPlayer = false;
};

struct EncounterWindowState {
    dnd::Encounter encounter;
    NewCombatantForm form;
    int hpDelta = 0; // shared amount field used by the damage/heal popup
};

void RenderAddForm(EncounterWindowState& s) {
    NewCombatantForm& f = s.form;
    const float w = ImGui::GetFontSize() * 6;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    const bool enter = ImGui::InputTextWithHint("##name", "Name", &f.name,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::Checkbox("Player", &f.isPlayer);
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("Init mod", &f.initiativeModifier);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("HP", &f.hp);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("AC", &f.armorClass);
    if (!f.isPlayer) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(w);
        ImGui::InputInt("Qty", &f.quantity);
    }
    f.hp = std::max(1, f.hp);
    f.armorClass = std::max(0, f.armorClass);
    f.quantity = std::clamp(f.quantity, 1, 20);

    ImGui::BeginDisabled(f.name.empty());
    if (ImGui::Button("Add combatant") || (enter && !f.name.empty())) {
        const int count = f.isPlayer ? 1 : f.quantity;
        for (int i = 1; i <= count; ++i) {
            dnd::Combatant c;
            c.name = count > 1 ? f.name + " " + std::to_string(i) : f.name;
            c.initiativeModifier = f.initiativeModifier;
            c.maxHp = c.hp = f.hp;
            c.armorClass = f.armorClass;
            c.isPlayer = f.isPlayer;
            s.encounter.add(std::move(c));
        }
        s.encounter.sortByInitiative();
        f.name.clear();
    }
    ImGui::EndDisabled();
}

void RenderConditionsCell(dnd::Combatant& c) {
    std::string summary;
    for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i)
        if (c.hasCondition(i)) summary += (summary.empty() ? "" : ", ") + std::string(dnd::kConditionNames[i]);
    if (ImGui::SmallButton(summary.empty() ? "+" : "Edit")) ImGui::OpenPopup("conditions");
    if (!summary.empty()) {
        ImGui::SameLine();
        ImGui::TextWrapped("%s", summary.c_str());
    }
    if (ImGui::BeginPopup("conditions")) {
        for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i) {
            bool on = c.hasCondition(i);
            if (ImGui::Checkbox(dnd::kConditionNames[i], &on)) c.toggleCondition(i);
        }
        ImGui::EndPopup();
    }
}

void RenderHpCell(EncounterWindowState& s, dnd::Combatant& c) {
    const float fraction = static_cast<float>(c.hp) / static_cast<float>(c.maxHp);
    const ImVec4 color = fraction > 0.5f ? ImVec4(0.30f, 0.70f, 0.30f, 1.0f)
                         : fraction > 0.0f ? ImVec4(0.85f, 0.60f, 0.15f, 1.0f)
                                           : ImVec4(0.60f, 0.15f, 0.15f, 1.0f);
    const std::string label = std::to_string(c.hp) + " / " + std::to_string(c.maxHp);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::ProgressBar(fraction, ImVec2(ImGui::GetFontSize() * 6, 0), label.c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::SmallButton("+/-")) {
        s.hpDelta = 0;
        ImGui::OpenPopup("hp");
    }
    if (ImGui::BeginPopup("hp")) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputInt("Amount", &s.hpDelta);
        s.hpDelta = std::max(0, s.hpDelta);
        if (ImGui::Button("Damage")) {
            s.encounter.applyDamage(c.id, s.hpDelta);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Heal")) {
            s.encounter.heal(c.id, s.hpDelta);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void RenderInitiativeTable(EncounterWindowState& s) {
    dnd::Encounter& e = s.encounter;
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
    if (!ImGui::BeginTable("initiative", 6, flags)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Init", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("AC", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 2);
    ImGui::TableSetupColumn("HP", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9);
    ImGui::TableSetupColumn("Conditions", ImGuiTableColumnFlags_WidthStretch, 1.2f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 1.5f);
    ImGui::TableHeadersRow();

    int toRemove = 0;
    auto& combatants = e.combatants();
    for (int i = 0; i < static_cast<int>(combatants.size()); ++i) {
        dnd::Combatant& c = combatants[i];
        ImGui::PushID(c.id);
        ImGui::TableNextRow();
        if (i == e.activeIndex())
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.25f, 0.40f, 0.65f, 0.65f)));

        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt("##init", &c.initiative, 0);
        if (ImGui::IsItemDeactivatedAfterEdit()) e.sortByInitiative();

        ImGui::TableNextColumn();
        if (c.isDefeated()) ImGui::TextDisabled("%s (defeated)", c.name.c_str());
        else ImGui::Text("%s%s", i == e.activeIndex() ? "> " : "", c.name.c_str());
        if (c.isPlayer) {
            ImGui::SameLine();
            ImGui::TextDisabled("[PC]");
        }

        ImGui::TableNextColumn();
        ImGui::Text("%d", c.armorClass);

        ImGui::TableNextColumn();
        RenderHpCell(s, c);

        ImGui::TableNextColumn();
        RenderConditionsCell(c);

        ImGui::TableNextColumn();
        if (ImGui::SmallButton("x")) toRemove = c.id;
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (toRemove != 0) e.remove(toRemove);
}
EncounterWindowState& state() {
    static EncounterWindowState s;
    return s;
}
} // namespace

std::string EncounterStatusLine() {
    const dnd::Encounter& e = state().encounter;
    if (!e.started()) return "";
    return "Round " + std::to_string(e.round()) + " - " + e.combatants()[e.activeIndex()].name + "'s turn";
}

void DrawEncounterPage(ToolContext& ctx) {
    EncounterWindowState& s = state();
    dnd::Encounter& e = s.encounter;

    if (ImGui::CollapsingHeader("Add combatant", ImGuiTreeNodeFlags_DefaultOpen)) RenderAddForm(s);
    ImGui::Separator();

    const bool empty = e.combatants().empty();
    ImGui::BeginDisabled(empty);
    if (ImGui::Button("Roll initiative (all)")) e.rollInitiative(ctx.rng, true);
    ImGui::SameLine();
    if (ImGui::Button("Roll initiative (NPCs)")) e.rollInitiative(ctx.rng, false);
    ImGui::SameLine();
    if (!e.started()) {
        if (ImGui::Button("Start combat")) e.start();
    } else {
        if (ImGui::Button("< Prev")) e.previousTurn();
        ImGui::SameLine();
        if (ImGui::Button("Next turn >")) e.nextTurn();
        ImGui::SameLine();
        if (ImGui::Button("End combat")) e.end();
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear all")) e.clear();
    ImGui::EndDisabled();

    if (e.started()) ImGui::Text("Round %d  -  %s's turn", e.round(), e.combatants()[e.activeIndex()].name.c_str());
    else ImGui::TextDisabled(empty ? "Add combatants to begin." : "Combat not started.");

    RenderInitiativeTable(s);
}

} // namespace MyApp
