// World page: the generator tabs (random encounters, weather, wild magic and trinkets, names and hooks).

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

// ---- Encounters ------------------------------------------------------------------------------

void GenerateEncounter(ToolContext& ctx, WorldPageState& s, const std::vector<std::string>& regionList) {
    const std::string biome = currentBiome(s, regionList);
    const std::string region = s.region > 0 ? regionList[static_cast<std::size_t>(s.region - 1)] : "";
    // Your own tables first: "<Region> Encounters", "<Region> > Encounters", "<Biome> Encounters".
    s.tableResult.reset();
    for (const std::string& name : {region + " Encounters", region + " > Encounters", biome + " Encounters"}) {
        if (name.rfind(' ', 0) == 0 || name.size() < 12) continue;
        for (const auto* t : FindTables(name))
            if (t->origin == "vault" && dnd::equalsIgnoreCase(t->name, name)) {
                s.tableResult = RollNamedTable(ctx, t->name);
                break;
            }
        if (s.tableResult) break;
    }
    if (s.tableResult) {
        PushHistory("world", ICON_FA_DRAGON, "Encounter", s.tableResult->table + ": " + s.tableResult->text);
        return;
    }
    dnd::EncounterRequest req;
    req.partyLevels = partyLevels(s);
    req.edition = settings().rulesEdition;
    req.difficulty = s.difficulty;
    req.biome = biome;
    const auto e = dnd::generateEncounter(MonstersForEdition(), req, ctx.rng);
    // Keep locked groups, replace the rest.
    std::vector<LockedGroup> next;
    for (const auto& g : s.groups)
        if (g.locked) next.push_back(g);
    for (const auto& g : e.groups)
        if (next.size() < 4) next.push_back({g, false});
    s.groups = next;
    std::vector<int> xp;
    for (const auto& g : s.groups)
        for (int i = 0; i < g.group.count; ++i) xp.push_back(g.group.monster->xp);
    s.rating = dnd::rateEncounter(req.partyLevels, xp, req.edition);
    if (s.groups.empty())
        Toast("No monsters found for that biome (load the bestiary?)", ToastKind::Warning);
    else {
        std::string text;
        for (const auto& g : s.groups)
            text += (text.empty() ? "" : ", ") + std::to_string(g.group.count) + "x " + g.group.monster->name;
        PushHistory("world", ICON_FA_DRAGON, "Encounter", text);
    }
}

void DrawEncounters(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    const auto regionList = regions();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    const std::string regionLabel = s.region > 0 && s.region <= static_cast<int>(regionList.size())
                                        ? regionList[static_cast<std::size_t>(s.region - 1)]
                                        : "No region";
    if (ImGui::BeginCombo("##region", regionLabel.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ui::Selectable("No region", s.region == 0)) s.region = 0;
        for (int i = 0; i < static_cast<int>(regionList.size()); ++i)
            if (ui::Selectable(regionList[static_cast<std::size_t>(i)].c_str(), s.region == i + 1)) s.region = i + 1;
        ImGui::EndCombo();
    }
    ui::Tooltip("Regions are notes tagged #region; each maps to a biome");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    const std::string biome = currentBiome(s, regionList);
    if (ImGui::BeginCombo("##biome", biome.empty() ? "Any biome" : biome.c_str())) {
        if (s.region == 0 && ui::Selectable("Any biome", s.biome == 0)) s.biome = 0;
        for (int i = 0; i < static_cast<int>(dnd::kBiomes.size()); ++i)
            if (ui::Selectable(dnd::kBiomes[static_cast<std::size_t>(i)],
                               biome == dnd::kBiomes[static_cast<std::size_t>(i)])) {
                if (s.region > 0) {
                    s.regionBiomes[regionList[static_cast<std::size_t>(s.region - 1)]] =
                        dnd::kBiomes[static_cast<std::size_t>(i)];
                    saveRegions(s);
                } else {
                    s.biome = i + 1;
                }
            }
        ImGui::EndCombo();
    }
    if (s.region > 0) ui::Tooltip("The biome used for this region (remembered)");
    const auto names = dnd::difficultyNames(settings().rulesEdition);
    std::vector<const char*> labels;
    labels.reserve(names.size());
    for (const auto& n : names) labels.push_back(n.c_str());
    s.difficulty = std::clamp(s.difficulty, 0, static_cast<int>(labels.size()) - 1);
    ui::FlowSameLine(ui::SegmentedControlWidth(labels.data(), static_cast<int>(labels.size())));
    ui::SegmentedControl("enc_diff", labels.data(), static_cast<int>(labels.size()), &s.difficulty);
    if (!campaigns().active() || campaigns().party.empty()) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ui::InputInt("PCs", &s.manualSize);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ui::InputInt("level", &s.manualLevel);
        s.manualSize = std::clamp(s.manualSize, 1, 10);
        s.manualLevel = std::clamp(s.manualLevel, 1, 20);
    } else {
        ImGui::TextColored(p.textMuted, "Party: %zu PCs from %s", campaigns().party.size(),
                           campaigns().campaign->name().c_str());
    }
    if (ui::PrimaryButton(ICON_FA_DICE "  Generate encounter")) GenerateEncounter(ctx, s, regionList);
    ui::Tooltip(
        "Rolls your \"<Region> Encounters\" / \"<Biome> Encounters\" vault table if there is one, else builds one "
        "from the bestiary");

    if (s.tableResult) {
        ImGui::TextColored(p.accent, ICON_FA_TABLE_LIST "  %s (%d)", s.tableResult->table.c_str(), s.tableResult->roll);
        DrawTaggedText(ctx, s.tableResult->text);
        for (const auto& n : s.tableResult->nested) DrawTaggedText(ctx, n.table + ": " + n.text);
        if (ImGui::SmallButton("Use the bestiary instead")) {
            s.tableResult.reset();
            s.region = 0;
        }
        return;
    }
    if (s.groups.empty()) return;
    if (s.rating) {
        ImGui::TextColored(p.textMuted, "%s, %d XP adjusted",
                           dnd::difficultyLabel(settings().rulesEdition, s.rating->rating).c_str(),
                           s.rating->adjustedXp);
    }
    std::vector<std::string> lines;
    for (std::size_t i = 0; i < s.groups.size(); ++i) {
        auto& g = s.groups[i];
        ImGui::PushID(static_cast<int>(i));
        if (ui::IconButton(g.locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN,
                           g.locked ? "Locked: kept when rerolling" : "Lock", g.locked))
            g.locked = !g.locked;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%dx", g.group.count);
        ImGui::SameLine();
        DrawTaggedText(ctx, "{@creature " + g.group.monster->name + "|" + g.group.monster->source + "}");
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "CR %s, %d XP each", g.group.monster->challenge.c_str(), g.group.monster->xp);
        lines.push_back("- " + std::to_string(g.group.count) + "x " + g.group.monster->name + " (CR " +
                        g.group.monster->challenge + ")");
        ImGui::PopID();
    }
    if (ui::Button(ICON_FA_KHANDA "  Send to the tracker")) {
        for (const auto& g : s.groups) AddMonsterToEncounter(ctx, g.group.monster->key(), g.group.count);
    }
    SaveButton("enc_save", "Encounter - " + (biome.empty() ? std::string("any biome") : biome), lines);
}

void saveDate(const WorldPageState& s);

// ---- Weather -----------------------------------------------------------------------------------

void DrawWeather(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    ImGui::Combo("##climate", &s.climate, dnd::kClimates.data(), static_cast<int>(dnd::kClimates.size()));
    ImGui::SameLine();
    std::vector<const char*> seasonLabels;
    seasonLabels.reserve(seasons().size());
    for (const auto& n : seasons()) seasonLabels.push_back(n.c_str());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::Combo("##season", &s.season, seasonLabels.data(), static_cast<int>(seasonLabels.size()));
    ImGui::SameLine();
    const std::string climate = dnd::kClimates[static_cast<std::size_t>(s.climate)];
    const std::string& season = seasons()[static_cast<std::size_t>(s.season)];
    if (ui::PrimaryButton(s.days.empty() ? ICON_FA_CLOUD_SUN "  Roll weather" : ICON_FA_FORWARD "  Next day")) {
        s.days.push_back(s.days.empty() ? dnd::startWeather(climate, season, ctx.rng)
                                        : dnd::nextWeather(s.days.back(), climate, season, ctx.rng));
        if (s.days.size() > 14) s.days.erase(s.days.begin());
        PushHistory("world", ICON_FA_CLOUD_SUN, "Weather", s.days.back().summary());
        saveDate(s);
    }
    if (!s.days.empty()) {
        ImGui::SameLine();
        if (ui::Button("Restart")) s.days.clear();
    }
    if (s.days.empty()) return;
    const auto& today = s.days.back();
    {
        ScopedFont font(fonts().heading, 1.15f);
        ImGui::TextUnformatted(today.summary().c_str());
    }
    std::vector<std::string> lines = {"- **Today:** " + today.summary()};
    for (const auto& e : today.effects()) {
        ImGui::Bullet();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(e.c_str());
        ImGui::PopTextWrapPos();
        lines.push_back("    - " + e);
    }
    if (s.days.size() > 1) {
        ImGui::TextColored(p.textMuted, "Previous days:");
        // Up to five earlier days, most recent first.
        const std::size_t earlier = s.days.size() - 1;
        for (std::size_t k = 0; k < std::min<std::size_t>(earlier, 5); ++k)
            ImGui::TextColored(p.textMuted, "  %s", s.days[earlier - 1 - k].summary().c_str());
    }
    SaveButton("weather_save", "Weather - " + climate + " " + season, lines);
}

// ---- Wild magic & trinkets ---------------------------------------------------------------------

void RollOddity(ToolContext& ctx, WorldPageState& s, const char* name) {
    const bool modern = settings().rulesEdition == 2024;
    const dnd::RandomTable* chosen = nullptr;
    for (const auto* t : FindTables(name))
        if (t->origin == "5etools" && t->name == name &&
            (!chosen || (modern ? t->source == "XPHB" : t->source == "PHB")))
            chosen = t;
    if (!chosen) {
        Toast(std::string("No \"") + name + "\" table found (run scripts/fetch_5etools.sh)", ToastKind::Warning);
        return;
    }
    const auto r = dnd::rollTable(*chosen, ctx.rng);
    s.oddities.insert(s.oddities.begin(),
                      std::string(name) + " (" + chosen->source + ", " + std::to_string(r.roll) + "): " + r.text);
    if (s.oddities.size() > 8) s.oddities.pop_back();
    PushHistory("world", ICON_FA_WAND_SPARKLES, name, dnd::monsterPlainText(r.text));
}

void DrawOddities(ToolContext& ctx, WorldPageState& s) {
    if (ui::PrimaryButton(ICON_FA_WAND_SPARKLES "  Wild magic surge")) RollOddity(ctx, s, "Wild Magic Surge");
    ImGui::SameLine();
    if (ui::Button(ICON_FA_GEM "  Trinket")) RollOddity(ctx, s, "Trinkets");
    ImGui::SameLine();
    ImGui::TextColored(palette().textMuted, "%s tables", settings().rulesEdition == 2024 ? "2024" : "2014");
    if (!s.oddities.empty()) {
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_BROOM, "Clear all")) s.oddities.clear();
    }
    std::vector<std::string> lines;
    int remove = -1;
    for (std::size_t i = 0; i < s.oddities.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ui::IconButton(ICON_FA_XMARK, "Remove")) remove = static_cast<int>(i);
        ImGui::SameLine();
        ImGui::BeginGroup();
        DrawTaggedText(ctx, s.oddities[i]);
        ImGui::EndGroup();
        ImGui::PopID();
        lines.push_back("- " + dnd::monsterPlainText(s.oddities[i]));
    }
    if (remove >= 0) s.oddities.erase(s.oddities.begin() + remove);
    if (!lines.empty()) SaveButton("odd_save", "Wild magic and trinkets", lines);
}

// ---- Names & hooks -----------------------------------------------------------------------------

void DrawNames(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    auto add = [&](const std::string& label, const std::string& value) {
        s.names.insert(s.names.begin(), {label, value, false});
        if (s.names.size() > 10) {
            // Drop the oldest unlocked entry.
            for (auto it = s.names.end(); it != s.names.begin();) {
                --it;
                if (!it->locked) {
                    s.names.erase(it);
                    break;
                }
            }
        }
    };
    if (ui::Button(ICON_FA_BEER_MUG_EMPTY "  Tavern")) add("Tavern", dnd::tavernName(s.lists, ctx.rng));
    ImGui::SameLine();
    if (ui::Button(ICON_FA_STORE "  Shop"))
        add("Shop", dnd::generateShopName(static_cast<dnd::ShopKind>(ctx.rng.uniform(0, 6)), ctx.rng));
    ImGui::SameLine();
    if (ui::Button(ICON_FA_CITY "  Settlement")) add("Settlement", dnd::settlementName(s.lists, ctx.rng));
    ImGui::SameLine();
    if (ui::Button(ICON_FA_COMMENTS "  Rumor")) add("Rumor", s.lists.pick("rumor", ctx.rng));
    std::vector<std::string> lines;
    int remove = -1;
    for (std::size_t i = 0; i < s.names.size(); ++i) {
        auto& n = s.names[i];
        ImGui::PushID(static_cast<int>(i));
        if (ui::IconButton(n.locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN, n.locked ? "Locked" : "Lock", n.locked))
            n.locked = !n.locked;
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_XMARK, "Remove")) remove = static_cast<int>(i);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%s:", n.label.c_str());
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(n.value.c_str());
        ImGui::PopTextWrapPos();
        lines.push_back("- **" + n.label + ":** " + n.value);
        ImGui::PopID();
    }
    if (remove >= 0) s.names.erase(s.names.begin() + remove);

    ImGui::Spacing();
    ui::SectionLabel("Plot hook");
    if (ui::Button(ICON_FA_DICE "  Hook")) {
        const dnd::PlotHook fresh = dnd::plotHook(s.lists, ctx.rng);
        if (!s.hasHook || !s.hookLocks[0]) s.hook.patron = fresh.patron;
        if (!s.hasHook || !s.hookLocks[1]) s.hook.task = fresh.task;
        if (!s.hasHook || !s.hookLocks[2]) s.hook.twist = fresh.twist;
        s.hasHook = true;
        PushHistory("world", ICON_FA_SCROLL, "Plot hook", s.hook.text());
    }
    ui::Tooltip("Lock the parts you like; the rest are rerolled");
    if (s.hasHook) {
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_XMARK, "Clear the plot hook")) {
            s.hasHook = false;
            s.hookLocks = {};
        }
    }
    if (s.hasHook) {
        const char* parts[] = {"Who", "Wants", "Twist"};
        std::string* values[] = {&s.hook.patron, &s.hook.task, &s.hook.twist};
        for (int i = 0; i < 3; ++i) {
            ImGui::PushID(100 + i);
            bool& locked = s.hookLocks[static_cast<std::size_t>(i)];
            if (ui::IconButton(locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN, locked ? "Locked" : "Lock", locked))
                locked = !locked;
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(p.textMuted, "%s:", parts[i]);
            ImGui::SameLine();
            ImGui::TextUnformatted(values[i]->c_str());
            ImGui::PopID();
        }
        lines.push_back("- **Plot hook:** " + s.hook.text());
    }
    if (!lines.empty()) SaveButton("names_save", "Names and hooks", lines);
}

} // namespace MyApp::wp
