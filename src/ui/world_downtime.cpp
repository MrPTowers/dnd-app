// World page: the Downtime tab (projects, crafting, working days).

#include "ui/world_page_internal.h"

#include "core/calendar.h"
#include "core/clock.h"
#include "core/config.h"
#include "core/downtime.h"
#include "core/note.h"
#include "core/quests.h"
#include "core/reorganize.h"
#include "core/shop.h"
#include "core/storage.h"
#include "core/tables.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "core/worldgen.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/monsters.h"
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
#include <array>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace MyApp::wp {

// ---- Downtime ----------------------------------------------------------------------------------

// Crafting: search the 5etools items, then the days, gold and tool by the character's edition.
// True when the days and gold come from the picked item (the fields are locked).
bool DrawCraftingPicker(WorldPageState& s, const std::string& who) {
    const Palette& p = palette();
    int edition = 2014;
    std::vector<std::string> tools;
    WithCharacter(who, [&](dnd::Character& c) {
        edition = c.edition;
        tools = c.toolProficiencies;
        return false;
    });
    const dnd::ReferenceData* ref = LoadedReference();
    if (!ref) {
        ui::WrapText(p.textMuted, "The 5etools items are still loading (or not set up): use Custom instead.");
        return false;
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    ImGui::InputTextWithHint("##craftq", ICON_FA_MAGNIFYING_GLASS " Item to craft (longsword, potion...)",
                             &s.craftQuery);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ui::InputInt("crafters", &s.crafters);
    s.crafters = std::clamp(s.crafters, 1, 8);
    ui::Tooltip("Characters working on it together split the days");
    const auto pick = [&](const dnd::RefEntry& e) { s.craftItem = e.name; };
    if (const std::string q = dnd::trim(s.craftQuery); q.size() >= 2 && q != s.craftItem) {
        // Names that start with the search first, then shorter names; no treasure; the version of the
        // character's edition when a name has two.
        std::vector<const dnd::RefEntry*> found;
        const std::string lower = dnd::toLower(q);
        for (const auto& e : ref->entries) {
            if (e.kind != dnd::RefKind::Item || !dnd::containsIgnoreCase(e.name, q)) continue;
            if ((e.reprinted && edition == 2024) || e.subtitle.rfind("Treasure", 0) == 0) continue;
            found.push_back(&e);
        }
        std::stable_sort(found.begin(), found.end(), [&](const dnd::RefEntry* a, const dnd::RefEntry* b) {
            const bool sa = dnd::toLower(a->name).rfind(lower, 0) == 0, sb = dnd::toLower(b->name).rfind(lower, 0) == 0;
            return sa != sb ? sa : a->name.size() < b->name.size();
        });
        if (found.size() > 8) found.resize(8);
        for (const auto* e : found)
            if (ui::Selectable((e->name + "  (" + e->subtitle + ")##" + e->key()).c_str())) {
                pick(*e);
                s.craftQuery = e->name;
            }
        if (found.empty()) ImGui::TextColored(p.textMuted, "No item matches.");
    }
    if (s.craftItem.empty()) return false;
    const dnd::RefEntry* e = FindReferenceEntry(dnd::RefKind::Item, s.craftItem, edition);
    if (!e) return false;
    const auto plan = dnd::craftingPlanFor(*e, edition, s.crafters);
    if (plan.possible) { // follows the character's edition and the crafters
        s.draft.daysNeeded = plan.days;
        s.draft.cost = plan.cost;
    }
    ImGui::Text("%s", s.craftItem.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%s", e->subtitle.c_str());
    ImGui::PushTextWrapPos(0);
    if (!plan.possible) {
        ImGui::TextColored(p.warning, "%s", plan.note.c_str());
    } else {
        ImGui::TextColored(p.textMuted, "%d days, %d gp in materials. %s.", plan.days, plan.cost, plan.note.c_str());
        if (!plan.tool.empty()) {
            // The tool part of "Arcana proficiency and Smith's Tools".
            const auto andPos = plan.tool.rfind(" and ");
            const std::string tool = andPos == std::string::npos ? plan.tool : plan.tool.substr(andPos + 5);
            const bool proficient = std::any_of(tools.begin(), tools.end(), [&](const std::string& t) {
                return dnd::containsIgnoreCase(t, tool) || dnd::containsIgnoreCase(tool, t);
            });
            ImGui::TextColored(proficient || tool.find("artisan") != std::string::npos ? p.textMuted : p.warning,
                               "Needs %s%s", plan.tool.c_str(),
                               proficient ? "" : (" (" + who + " isn't proficient with it)").c_str());
        }
    }
    ImGui::PopTextWrapPos();
    return plan.possible;
}

void DrawDowntime(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    if (!campaigns().active()) {
        ImGui::TextColored(p.textMuted, "Open a campaign to track its downtime.");
        return;
    }
    loadDowntime(s);
    if (ImGui::Checkbox("Party in downtime", &s.inDowntime))
        campaigns().campaign->setProperty("downtime", s.inDowntime ? "on" : "off");
    ui::Tooltip("While this is on, every day that passes on the clock works the projects below. Turn it off "
                "for travel and adventuring days.");
    ImGui::SameLine();
    ImGui::BeginDisabled(!s.calendar.valid());
    const auto pass = [&](int days) {
        const bool was = s.inDowntime;
        s.inDowntime = true; // these buttons are downtime by definition
        advanceClock(ctx, s, 1440LL * days);
        s.inDowntime = was;
    };
    if (ui::Button("+1 day")) pass(1);
    ui::Tooltip("A day of downtime passes on the clock, and every project gets a day of work");
    ImGui::SameLine();
    if (ui::Button("+1 workweek")) pass(5);
    ui::Tooltip("Five days of downtime (Xanathar's workweek)");
    ImGui::EndDisabled();

    // The projects.
    int remove = -1;
    bool changed = false;
    if (s.downtime.empty()) ImGui::TextColored(p.textMuted, "No projects yet: add one below.");
    // The bar leaves room for each row's buttons: the widest row of them drawn (#312).
    const ImGuiID rowButtons = ui::MeasureKey("##downtime_buttons");
    for (std::size_t i = 0; i < s.downtime.size(); ++i) {
        auto& d = s.downtime[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(d.done() ? p.success : p.text, "%s", d.character.c_str());
        ImGui::SameLine();
        ImGui::TextUnformatted((d.activity + (d.detail.empty() ? "" : ": " + d.detail)).c_str());
        const float buttons =
            ui::MeasuredWidth(rowButtons, ImGui::GetFrameHeight() * 3 + ImGui::CalcTextSize("Pay 1000 gp").x +
                                              ImGui::GetStyle().ItemSpacing.x * 3) +
            ImGui::GetStyle().ItemSpacing.x;
        ImGui::ProgressBar(static_cast<float>(d.daysDone) / static_cast<float>(std::max(1, d.daysNeeded)),
                           ImVec2(ImGui::GetContentRegionAvail().x - buttons, 0),
                           (std::to_string(d.daysDone) + " / " + std::to_string(d.daysNeeded) + " days").c_str());
        ImGui::SameLine();
        ui::BeginMeasured();
        if (d.cost > 0 && !d.paid) {
            if (ImGui::SmallButton(("Pay " + std::to_string(d.cost) + " gp").c_str())) {
                std::string note;
                bool enough = false;
                WithCharacter(d.character, [&](dnd::Character& c) {
                    enough = dnd::changeCoins(c.coins, 3, -d.cost, &note);
                    return enough;
                });
                if (enough) {
                    d.paid = true;
                    changed = true;
                    Toast(d.character + " paid " + std::to_string(d.cost) + " gp" +
                              (note.empty() ? "" : " (" + note + ")"),
                          ToastKind::Success);
                } else {
                    Toast(d.character + " doesn't have " + std::to_string(d.cost) + " gp", ToastKind::Warning);
                }
            }
            ui::Tooltip("Take the cost from the character's coins (larger coins are broken as needed)");
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_CHECK, "##paid")) {
                d.paid = true;
                changed = true;
            }
            ui::Tooltip("Mark it paid without taking coins");
        } else {
            ImGui::TextColored(p.textMuted, "%s", d.cost > 0 ? (std::to_string(d.cost) + " gp paid").c_str() : "free");
        }
        ImGui::SameLine();
        if (!d.done() && ui::SmallIconButton(ICON_FA_FORWARD, "##one")) {
            ++d.daysDone;
            if (d.done()) AppendToSession("Downtime", {finishProject(d)});
            changed = true;
        }
        if (!d.done()) ui::Tooltip("Work one day on this project only (the clock doesn't move)");
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##remove")) remove = static_cast<int>(i);
        ui::Tooltip(d.done() ? "Clear this finished project" : "Drop this project");
        ui::EndMeasured(rowButtons);
        ImGui::PopID();
    }
    bool removed = false; // #455: the save below gets an Undo
    if (remove >= 0) {
        s.downtime.erase(s.downtime.begin() + remove);
        changed = removed = true;
    }

    // A new project.
    ImGui::Spacing();
    ui::SectionLabel("New project");
    const auto names = CampaignCharacterNames();
    if (names.empty()) {
        ImGui::TextColored(p.textMuted, "The campaign has no characters yet.");
    } else {
        const auto& activities = dnd::downtimeActivities();
        s.draftCharacter = std::clamp(s.draftCharacter, 0, static_cast<int>(names.size()) - 1);
        s.draftActivity = std::clamp(s.draftActivity, 0, static_cast<int>(activities.size()) - 1);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
        if (ImGui::BeginCombo("##who", names[static_cast<std::size_t>(s.draftCharacter)].c_str())) {
            for (int k = 0; k < static_cast<int>(names.size()); ++k)
                if (ui::Selectable(names[static_cast<std::size_t>(k)].c_str(), k == s.draftCharacter))
                    s.draftCharacter = k;
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13);
        const auto apply = [&](int k) {
            s.draftActivity = k;
            s.draft.daysNeeded = activities[static_cast<std::size_t>(k)].days;
            s.draft.cost = activities[static_cast<std::size_t>(k)].cost;
        };
        if (!s.draftReady) {
            apply(s.draftActivity);
            s.draftReady = true;
        }
        if (ImGui::BeginCombo("##what", activities[static_cast<std::size_t>(s.draftActivity)].name)) {
            for (int k = 0; k < static_cast<int>(activities.size()); ++k)
                if (ui::Selectable(activities[static_cast<std::size_t>(k)].name, k == s.draftActivity)) apply(k);
            ImGui::EndCombo();
        }
        const auto& activity = activities[static_cast<std::size_t>(s.draftActivity)];
        const bool scroll = std::string(activity.name) == "Scribing a spell scroll";
        const std::string& who = names[static_cast<std::size_t>(s.draftCharacter)];
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(p.textMuted, "%s", activity.rules);
        ImGui::PopTextWrapPos();
        if (scroll) {
            int edition = 2014;
            WithCharacter(who, [&](dnd::Character& c) {
                edition = c.edition;
                return false;
            });
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ImGui::SliderInt("spell level", &s.draftScrollLevel, 0, 9, s.draftScrollLevel ? "%d" : "cantrip");
            const auto cost = dnd::spellScrollCost(s.draftScrollLevel, edition);
            s.draft.daysNeeded = cost.days;
            s.draft.cost = cost.cost;
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%d rules", edition);
        }
        const bool crafting = std::string(activity.name) == "Crafting";
        const bool planned = crafting && DrawCraftingPicker(s, who);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
        if (!crafting)
            ImGui::InputTextWithHint("##detail", scroll ? "Spell (Fireball)" : "Detail (Elvish, the temple of...)",
                                     &s.draft.detail);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ImGui::BeginDisabled(scroll || planned);
        ui::InputInt("days", &s.draft.daysNeeded);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ui::InputInt("gp", &s.draft.cost, 5, 50);
        ImGui::EndDisabled();
        s.draft.daysNeeded = std::clamp(s.draft.daysNeeded, 1, 10000);
        s.draft.cost = std::clamp(s.draft.cost, 0, 10000000);
        ImGui::SameLine();
        ImGui::BeginDisabled(crafting && s.craftItem.empty());
        const bool addProject = ui::PrimaryButton(ICON_FA_PLUS "  Add");
        ImGui::EndDisabled();
        if (addProject) {
            dnd::DowntimeProject project = s.draft;
            project.character = who;
            project.activity = activity.name;
            project.detail = dnd::trim(project.detail);
            project.daysDone = 0;
            project.paid = project.cost == 0;
            project.item = scroll && !project.detail.empty() ? "Spell Scroll (" + project.detail + ")" : "";
            if (crafting) {
                project.detail = s.craftItem;
                project.item = s.craftItem;
            }
            s.downtime.push_back(project);
            s.draft.detail.clear();
            changed = true;
        }
    }
    std::optional<UndoableDelete> undo;
    if (removed) undo.emplace("Removed the downtime project");
    if (changed) saveDowntime(s);
}

} // namespace MyApp::wp
