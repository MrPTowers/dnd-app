// Characters page: the party roll feed beside the sheet.

#include "ui/characters_page_internal.h"

#include "ui/app_state.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

namespace MyApp::chars {

// The party's roll feed from the roll history: the characters' rolls and casts, TaleSpire rolls, items the
// DM gave from the Reference, and the DM's own dice rolls when the setting allows. Hidden (GM) rolls never.
std::vector<dnd::FeedRoll> rollFeed() {
    std::vector<dnd::FeedRoll> feed;
    for (const auto& e : History()) {
        if (feed.size() >= 25) break;
        if (e.hidden || (e.tool != "Dice" && e.tool != "Spell" && e.tool != "TaleSpire" && e.tool != "Gift")) continue;
        const bool party = e.pageId == kPage || e.tool == "TaleSpire"; // a gift's text says the DM gave it
        if (!party && !settings().shareDmRolls) continue;
        feed.push_back({e.time, party ? "" : "DM", e.text});
    }
    return feed;
}

// The character's rolls, newest first: the DM's from the sheet and the player's from their page.
void DrawRollFeed(SheetState& s, const dnd::Character& c, float width) {
    const Palette& p = palette();
    ui::BeginPanel("roll_feed", ImVec2(width, 0));
    ui::SectionLabel(ICON_FA_DICE "  Rolls");
    const std::string prefix = c.name + ": ";
    ImGui::SameLine();
    ui::BeginRightAligned("feed_tools");
    const bool clear = ui::IconButton(ICON_FA_BROOM, "Clear the roll log");
    ui::EndRightAligned();
    if (clear) ImGui::OpenPopup("clear_rolls");
    if (ImGui::BeginPopup("clear_rolls")) {
        if (ImGui::MenuItem(("Clear " + c.name + "'s rolls").c_str())) {
            const std::string name = c.name, token = c.playerToken;
            ui::RequestConfirm("Clear " + name + "'s rolls?",
                               "They leave this feed, the roll history and the players' pages.", "Clear",
                               [name, token, prefix] {
                                   RemoveHistoryIf([&](const HistoryEntry& e) { return e.text.rfind(prefix, 0) == 0; });
                                   state().playerRolls.erase(token);
                                   state().publishedAt = -1;
                                   Toast(name + "'s rolls cleared", ToastKind::Info);
                               });
        }
        if (ImGui::MenuItem("Clear the whole roll log")) {
            ui::RequestConfirm("Clear the whole roll log?",
                               "Every roll leaves the roll history, the sheets and the players' shared feed.", "Clear",
                               [] {
                                   ClearHistory();
                                   state().playerRolls.clear();
                                   state().publishedAt = -1;
                                   Toast("Roll log cleared", ToastKind::Info);
                               });
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 4);
    if (ui::IconButton(ICON_FA_XMARK, "Hide the roll feed (the dice button in the header brings it back)"))
        s.feedOpen = false;
    // Filters by kind, like D&D Beyond's game log.
    static const char* kinds[] = {"All", "Attacks", "Damage", "Saves", "Checks", "Other"};
    static const char* keys[] = {"", "attack", "damage", "save", "check", "other"};
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##feedkind", &s.feedKind, kinds, 6);
    int shown = 0;
    for (const auto& entry : History()) {
        if (entry.text.rfind(prefix, 0) != 0) continue;
        if (s.feedKind > 0) {
            const std::string rest = entry.text.substr(prefix.size());
            if (dnd::rollKind(rest.substr(0, rest.find(": "))) != keys[s.feedKind]) continue;
        }
        ImGui::PushID(shown);
        ImGui::TextColored(p.textMuted, "%s", entry.time.c_str());
        ImGui::PushTextWrapPos(0);
        const std::string text = entry.text.substr(prefix.size());
        const auto colon = text.find(": ");
        if (colon != std::string::npos) { // "Arcana: 1d20+5 [12] + 5 = 17": the name, then the roll
            ImGui::TextUnformatted(text.substr(0, colon).c_str());
            ImGui::TextColored(p.accent, "%s", text.substr(colon + 2).c_str());
        } else {
            ImGui::TextUnformatted(text.c_str());
        }
        if (!entry.awaitingResult.empty()) ImGui::TextColored(p.textMuted, "Waiting for TaleSpire...");
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        ImGui::PopID();
        if (++shown >= 60) break;
    }
    if (shown == 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
        ImGui::TextWrapped("No rolls yet. Rolls from the sheet and the player's page show here.");
        ImGui::PopStyleColor();
    }
    ui::EndPanel();
}

} // namespace MyApp::chars
