// Stats per character over the campaign (natural 20s and 1s, damage, kills, gold), recorded as play
// happens and kept in DnD Toolbox/Stats.json; shown on the Campaign page and the players' Campaign tab.

#include "core/campaign_stats.h"
#include "core/storage.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

namespace MyApp {

namespace {

struct StatsState {
    std::string folder; // the campaign they belong to
    dnd::CampaignStats stats;
    std::string pageJson = "[]";
};

StatsState& state() {
    static StatsState s;
    return s;
}

std::string statsPath() { return campaigns().campaign->dataDir() + "/Stats.json"; }

// The active campaign's stats (read when the campaign changes); nullptr without a campaign.
StatsState* load() {
    if (!campaigns().active()) return nullptr;
    StatsState& s = state();
    if (s.folder != campaigns().campaign->folder()) {
        s.folder = campaigns().campaign->folder();
        const auto text = dnd::readFile(statsPath());
        s.stats = text ? dnd::statsFromJson(*text) : dnd::CampaignStats{};
        s.pageJson = dnd::statsPageJson(s.stats);
    }
    return &s;
}

void save(StatsState& s) {
    s.pageJson = dnd::statsPageJson(s.stats);
    std::string error;
    if (!dnd::writeFileAtomic(statsPath(), dnd::statsToJson(s.stats), &error))
        Toast("Couldn't save the campaign stats: " + error, ToastKind::Error);
}

} // namespace

void RecordRollStats(const std::string& text) {
    StatsState* s = load();
    if (s && dnd::recordRoll(s->stats, text, CampaignCharacterNames())) save(*s);
}

void RecordKill(const std::string& who) {
    StatsState* s = load();
    if (!s || who.empty()) return;
    ++s->stats[who].kills;
    save(*s);
}

void RecordGold(const std::string& who, long long copper) {
    StatsState* s = load();
    if (!s || who.empty() || copper <= 0) return;
    s->stats[who].goldCp += copper;
    save(*s);
}

std::string CampaignStatsPageJson() {
    const StatsState* s = load();
    return s ? s->pageJson : "[]";
}

void DrawCampaignStats() {
    const Palette& p = palette();
    StatsState* s = load();
    if (!s) return;
    if (s->stats.empty()) {
        ImGui::TextColored(p.textMuted,
                           "Nothing yet: rolls from the sheets and player pages, kills from damage players "
                           "send, and loot shares are counted as you play.");
        return;
    }
    if (ImGui::BeginTable("##stats", 7, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        for (const char* h : {"Character", "Nat 20", "Nat 1", "Damage", "Biggest hit", "Kills", "Gold"})
            ImGui::TableSetupColumn(h);
        ImGui::TableHeadersRow();
        for (const auto& [name, st] : s->stats) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name.c_str());
            for (const long long v :
                 {static_cast<long long>(st.nat20), static_cast<long long>(st.nat1), static_cast<long long>(st.damage),
                  static_cast<long long>(st.biggestHit), static_cast<long long>(st.kills), st.goldCp / 100}) {
                ImGui::TableNextColumn();
                ImGui::Text("%lld", v);
            }
        }
        ImGui::EndTable();
    }
    ImGui::TextColored(p.textMuted, "Natural 20s and 1s from %s d20 rolls; damage is what was rolled.",
                       [&] {
                           int n = 0;
                           for (const auto& entry : s->stats) n += entry.second.rolls;
                           return std::to_string(n);
                       }()
                           .c_str());
    if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT " Reset"))
        ui::RequestConfirm("Reset the campaign stats?", "Every character's numbers go back to zero.", "Reset", [] {
            if (StatsState* st = load()) {
                st->stats.clear();
                save(*st);
            }
        });
}

} // namespace MyApp
