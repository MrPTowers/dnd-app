// Spell slots, pact magic and class resources for party members (Campaign page and the
// encounter tracker's PC rows). Changes are saved to the party member note right away.

#include "core/campaign.h"
#include "core/settings.h"
#include "core/spells.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <string>

namespace MyApp {

namespace {

// SameLine, or a new line when `width` no longer fits.
void Flow(float width, float spacing) {
    ImGui::SameLine(0, spacing);
    if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
}

const char* const kOrdinals[] = {"1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th", "9th"};

// One row of pips: filled = available. Click an available pip to spend one, a spent pip to
// get it back. Returns true if `used` changed.
bool Pips(const char* id, int max, int& used, const ImVec4& color) {
    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < max; ++i) {
        if (i) ImGui::SameLine(0, 1);
        ImGui::PushID(i);
        const bool available = i < max - used;
        ImGui::PushStyleColor(ImGuiCol_Text, available ? color : ui::WithAlpha(palette().textMuted, 0.45f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1, ImGui::GetStyle().FramePadding.y));
        if (ImGui::SmallButton(available ? ICON_FA_CIRCLE : ICON_FA_CIRCLE_DOT)) {
            used = std::clamp(used + (available ? 1 : -1), 0, max);
            changed = true;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}

std::string spellListsDir() { return dnd::userFile("spell-lists"); }

} // namespace

bool DrawSlotPips(dnd::PartyMember& m) {
    const Palette& p = palette();
    bool changed = false;
    bool first = true;
    for (std::size_t lvl = 0; lvl < 9; ++lvl) {
        if (m.slotsMax[lvl] <= 0) continue;
        if (!first) ImGui::SameLine(0, 8);
        first = false;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%d", static_cast<int>(lvl + 1));
        ImGui::SameLine(0, 2);
        if (Pips(kOrdinals[lvl], m.slotsMax[lvl], m.slotsUsed[lvl], p.accent)) changed = true;
        ui::Tooltip((std::string(kOrdinals[lvl]) +
                     "-level slots: " + std::to_string(m.slotsMax[lvl] - m.slotsUsed[lvl]) + " of " +
                     std::to_string(m.slotsMax[lvl]) + " left. Click to spend or restore.")
                        .c_str());
    }
    if (m.pactSlots > 0) {
        if (!first) ImGui::SameLine(0, 8);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "Pact %d", m.pactLevel);
        ImGui::SameLine(0, 2);
        if (Pips("pact", m.pactSlots, m.pactUsed, p.info)) changed = true;
        ui::Tooltip("Pact magic slots (recharge on a short rest)");
    }
    return changed;
}

void DrawMemberResources(dnd::PartyMember& m) {
    const Palette& p = palette();
    bool changed = false;
    if (m.hasSpellSlots()) {
        ImGui::TextColored(p.textMuted, ICON_FA_WAND_SPARKLES "  Slots");
        ImGui::SameLine();
        changed |= DrawSlotPips(m);
    }
    for (std::size_t i = 0; i < m.resources.size(); ++i) {
        auto& r = m.resources[i];
        if (i > 0 || m.hasSpellSlots())
            Flow(ImGui::CalcTextSize(r.name.c_str()).x + ImGui::GetFontSize() * 1.2f * static_cast<float>(r.max), 16);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%s", r.name.c_str());
        ImGui::SameLine(0, 2);
        ImGui::PushID(static_cast<int>(i));
        changed |= Pips("res", r.max, r.used, p.success);
        ImGui::PopID();
        ui::Tooltip((r.name + ": recharges on a " + (r.shortRest ? "short" : "long") + " rest").c_str());
    }
    if (!m.hasSpellSlots() && m.resources.empty()) {
        ImGui::TextColored(p.textMuted, "No spell slots or resources. Edit the member to add them.");
    } else {
        Flow(ImGui::CalcTextSize(ICON_FA_MUG_HOT "  Short rest" ICON_FA_BED "  Long rest").x +
                 ImGui::GetStyle().FramePadding.x * 4 + ImGui::GetStyle().ItemSpacing.x,
             16);
        if (ImGui::SmallButton(ICON_FA_MUG_HOT "  Short rest")) {
            m.shortRest();
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_BED "  Long rest")) {
            m.longRest();
            changed = true;
        }
    }
    if (!m.spellList.empty()) {
        const auto prepared = PreparedSpellsFor(m.spellList);
        const auto list =
            prepared.empty()
                ? dnd::loadSpellList(dnd::spellListPath(spellListsDir(), m.spellList)).value_or(dnd::SpellList{})
                : dnd::SpellList(prepared.begin(), prepared.end());
        std::string text;
        for (const auto& spell : list) text += (text.empty() ? "" : ", ") + spell;
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(
            p.textMuted,
            "%s %s:", prepared.empty() ? ICON_FA_BOOK_OPEN "  Spell list" : ICON_FA_WAND_SPARKLES "  Prepared today",
            m.spellList.c_str());
        ImGui::SameLine();
        ImGui::TextUnformatted(text.empty() ? "(empty)" : text.c_str());
        ImGui::PopTextWrapPos();
    }
    if (changed) UpdatePartyMember(m);
}

void DrawResourceEditor(dnd::PartyMember& m) {
    const Palette& p = palette();
    ui::SectionLabel("Spell slots");
    const float n = ImGui::GetFontSize() * 2.6f;
    for (std::size_t lvl = 0; lvl < 9; ++lvl) {
        if (lvl) ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextColored(p.textMuted, "%s", kOrdinals[lvl]);
        ImGui::SetNextItemWidth(n);
        ImGui::PushID(static_cast<int>(lvl));
        ImGui::InputInt("##slots", &m.slotsMax[lvl], 0);
        m.slotsMax[lvl] = std::clamp(m.slotsMax[lvl], 0, 9);
        m.slotsUsed[lvl] = std::min(m.slotsUsed[lvl], m.slotsMax[lvl]);
        ImGui::PopID();
        ImGui::EndGroup();
    }
    ImGui::SetNextItemWidth(n);
    ImGui::InputInt("Pact slots", &m.pactSlots, 0);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(n);
    ImGui::InputInt("Pact slot level", &m.pactLevel, 0);
    m.pactSlots = std::clamp(m.pactSlots, 0, 9);
    m.pactLevel = std::clamp(m.pactLevel, 1, 5);
    m.pactUsed = std::min(m.pactUsed, m.pactSlots);
    if (ImGui::SmallButton(ICON_FA_WAND_MAGIC_SPARKLES "  Fill from class & level")) {
        const auto standard = dnd::standardSlots(m.className, m.level, settings().rulesEdition);
        m.slotsMax = standard.slots;
        m.pactSlots = standard.pactSlots;
        m.pactLevel = std::max(1, standard.pactLevel);
        m.slotsUsed.fill(0);
        m.pactUsed = 0;
        if (!m.hasSpellSlots()) Toast("No spell slots for \"" + m.className + "\"", ToastKind::Info);
    }
    ui::Tooltip("Full, half and third casters (write e.g. \"Fighter (Eldritch Knight)\") and warlock pact magic");

    ImGui::Spacing();
    ui::SectionLabel("Class resources");
    int remove = -1;
    for (std::size_t i = 0; i < m.resources.size(); ++i) {
        auto& r = m.resources[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
        ImGui::InputTextWithHint("##name", "Rage, Ki, ...", &r.name);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(n);
        ImGui::InputInt("uses", &r.max, 0);
        r.max = std::clamp(r.max, 1, 30);
        r.used = std::min(r.used, r.max);
        ImGui::SameLine();
        int rest = r.shortRest ? 0 : 1;
        const char* rests[] = {"Short rest", "Long rest"};
        if (ui::SegmentedControl("rest", rests, 2, &rest)) r.shortRest = rest == 0;
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_TRASH, "Remove")) remove = static_cast<int>(i);
        ImGui::PopID();
    }
    if (remove >= 0) m.resources.erase(m.resources.begin() + remove);
    if (ImGui::SmallButton(ICON_FA_PLUS "  Add resource")) m.resources.push_back({"", 1, 0, false});
    // Drop unnamed resources when saving is up to the caller; keep the row while editing.

    ImGui::Spacing();
    ui::SectionLabel("Spell list");
    const auto lists = dnd::listSpellListNames(spellListsDir());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo("##spell_list", m.spellList.empty() ? "None" : m.spellList.c_str())) {
        if (ImGui::Selectable("None", m.spellList.empty())) m.spellList.clear();
        for (const auto& name : lists)
            if (ImGui::Selectable(name.c_str(), name == m.spellList)) m.spellList = name;
        ImGui::EndCombo();
    }
    ui::Tooltip("A list from the Spells page; its prepared spells show beside the slots");
}

} // namespace MyApp
