// World page: random encounters (region / biome / difficulty, your own tables first), weather
// day to day, wild magic and trinkets, names, plot hooks and rumors.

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
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace MyApp {

namespace wp {

WorldPageState& state();

// Seasons of the campaign calendar (Calendar.md), or a default list.
const std::vector<std::string>& seasons() {
    static const std::vector<std::string> fallback = {"Spring", "Summer", "Monsoon", "Fall", "Winter"};
    const auto& c = state().calendar;
    return c.valid() && !c.seasons.empty() ? c.seasons : fallback;
}

std::string regionsPath() { return dnd::userFile("region_biomes.txt"); }

WorldPageState& state() {
    static WorldPageState s; // NOLINT: function-local singleton
    if (!s.loaded) {
        s.loaded = true;
        s.lists = dnd::loadWorldLists(dnd::assetPath("data/world.txt"));
        std::ifstream in(regionsPath());
        std::string line;
        while (std::getline(in, line)) {
            const auto tab = line.find('\t');
            if (tab != std::string::npos) s.regionBiomes[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }
    return s;
}

void saveRegions(const WorldPageState& s) {
    std::string text;
    for (const auto& [r, b] : s.regionBiomes) {
        text += r;
        text += '\t';
        text += b;
        text += '\n';
    }
    dnd::writeFileAtomic(regionsPath(), text);
}

// Region notes (tagged #region) in the vault.
std::vector<std::string> regions() {
    std::vector<std::string> out;
    if (!vaultStore().ready()) return out;
    for (const auto* n : vaultStore().index().withTag("region")) out.push_back(n->title);
    std::sort(out.begin(), out.end());
    return out;
}

// A first guess of the biome from the region's name.
std::string guessBiome(const std::string& region) {
    const std::string r = dnd::toLower(region);
    static const std::vector<std::pair<std::vector<const char*>, const char*>> rules = {
        {{"marsh", "swamp", "bog", "wetland", "fen"}, "swamp"},
        {{"forest", "wood", "timber", "wild", "grove", "jungle"}, "forest"},
        {{"desert", "sand", "dune", "waste"}, "desert"},
        {{"mountain", "peak", "divide", "wall", "spire", "crag"}, "mountain"},
        {{"coast", "isle", "sea", "sailor", "port", "shore", "bay"}, "coastal"},
        {{"plain", "field", "grass", "steppe", "meadow", "spring"}, "grassland"},
        {{"ice", "frost", "snow", "arctic", "tundra", "boreal"}, "arctic"},
        {{"hill", "highland"}, "hill"},
        {{"city", "town", "capital"}, "urban"},
        {{"plane", "feywild", "shadowfell", "astral"}, "planar"},
        {{"under", "cave", "deep"}, "underdark"}};
    for (const auto& [words, biome] : rules)
        for (const char* w : words)
            if (r.find(w) != std::string::npos) return biome;
    return "forest";
}

std::vector<int> partyLevels(const WorldPageState& s) {
    std::vector<int> levels;
    if (campaigns().active())
        for (const auto& m : campaigns().party) levels.push_back(m.level);
    if (levels.empty()) levels.assign(static_cast<std::size_t>(s.manualSize), s.manualLevel);
    return levels;
}

std::string currentBiome(WorldPageState& s, const std::vector<std::string>& regionList) {
    if (s.region > 0 && s.region <= static_cast<int>(regionList.size())) {
        const std::string& r = regionList[static_cast<std::size_t>(s.region - 1)];
        const auto it = s.regionBiomes.find(r);
        return it != s.regionBiomes.end() ? it->second : guessBiome(r);
    }
    return s.biome > 0 ? dnd::kBiomes[static_cast<std::size_t>(s.biome - 1)] : "";
}

void SaveNote(const std::string& title, const std::vector<std::string>& lines) {
    if (!vaultStore().ready()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string folder = LayoutFolder("generated");
    const std::string prefix = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(title);
    std::string rel = prefix + ".md";
    for (int n = 2; dnd::fileStamp(vault.absolutePath(rel)).exists; ++n) rel = prefix + " " + std::to_string(n) + ".md";
    dnd::Note note = dnd::Note::parse("");
    note.setList("tags", {"generated", "dnd-toolbox/generated"});
    std::string body = "# " + title + "\n\n";
    for (const auto& l : lines) body += l + "\n";
    note.body = body;
    CreateVaultNote(rel, note.serialize());
}

void SaveButton(const char* id, const std::string& title, const std::vector<std::string>& lines) {
    if (!vaultStore().ready()) return;
    ImGui::SameLine();
    ImGui::PushID(id);
    if (ui::IconButton(ICON_FA_FILE_CIRCLE_PLUS, ("Save as a note in " + LayoutFolder("generated")).c_str()))
        SaveNote(title, lines);
    ImGui::PopID();
}

// ---- Travel ------------------------------------------------------------------------------------

void DrawTravel(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    struct Vehicle {
        const char* name;
        double mph;
    };
    static const Vehicle vehicles[] = {{"On foot / mounted", 0}, {"Rowboat", 1.5}, {"Keelboat", 1}, {"Longship", 3},
                                       {"Sailing ship", 2},      {"Warship", 2.5}, {"Galley", 4}};
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    ui::InputFloat("miles", &s.miles, 1, 10, "%.1f");
    s.miles = std::clamp(s.miles, 0.0f, 10000.0f);
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_MAP_LOCATION_DOT, "Measure a route on a map")) OpenMapRoute();
    ImGui::SameLine();
    std::vector<const char*> names;
    names.reserve(std::size(vehicles));
    for (const auto& v : vehicles) names.push_back(v.name);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    ImGui::Combo("##vehicle", &s.vehicle, names.data(), static_cast<int>(names.size()));
    if (s.vehicle == 0) {
        const char* paces[] = {"Slow", "Normal", "Fast"};
        ui::SegmentedControl("pace", paces, 3, &s.pace);
        ImGui::SameLine();
    }
    ImGui::Checkbox("Difficult terrain", &s.difficult);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    ImGui::SliderFloat("##hours", &s.hoursPerDay, 1, s.vehicle == 0 ? 16 : 24, "%.0f h travel a day");
    ui::Tooltip("Beyond 8 hours a day on foot is a forced march. Ships with a full crew can sail 24 hours.");

    dnd::TravelPlan plan;
    plan.miles = s.miles;
    plan.pace = static_cast<dnd::TravelPace>(s.pace);
    plan.mph = vehicles[s.vehicle].mph;
    plan.difficultTerrain = s.difficult;
    plan.hoursPerDay = s.hoursPerDay;
    const auto r = dnd::planTravel(plan);
    ImGui::Text("%.1f mph, %.1f hours of travel: %d %s", r.mph, r.hours, r.days, r.days == 1 ? "day" : "days");
    if (!r.paceEffect.empty()) ImGui::TextColored(p.textMuted, "%s", r.paceEffect.c_str());
    if (!r.forcedMarchDcs.empty() && s.vehicle == 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, p.warning);
        ImGui::TextWrapped("%s", dnd::forcedMarchText(r.forcedMarchDcs).c_str());
        ImGui::PopStyleColor();
    }
    ImGui::BeginDisabled(!s.calendar.valid());
    if (ui::PrimaryButton(ICON_FA_ROUTE "  Travel (advance the clock)")) {
        // Travelling days, then resting until the next morning between them.
        const long long minutes = static_cast<long long>(r.days - 1) * 1440 + std::llround(r.hoursLastDay * 60);
        advanceClock(ctx, s, minutes);
        PushHistory("world", ICON_FA_ROUTE, "Travel",
                    std::to_string(static_cast<int>(s.miles)) + " miles in " + std::to_string(r.days) + " days");
        Toast("Arrived: " + dnd::formatGameTime(s.now, s.calendar), ToastKind::Success);
    }
    ImGui::EndDisabled();
    if (!s.days.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "Weather is rolled for each new day");
    }
}

// The route window (opened from Travel or the Maps tab) and the days its journeys pass.
void DrawRouteWindow(ToolContext& ctx, WorldPageState& s) {
    DrawMapRouteWindow(&s.miles);
    if (const int days = TakeJourneyDays(); days > 0) { // Next day on a journey: calendar and weather
        if (s.calendar.valid()) {
            advanceClock(ctx, s, 1440LL * days);
            saveDate(s);
            Toast("A day passes: " + dnd::formatGameTime(s.now, s.calendar) +
                      (s.days.empty() ? std::string() : " - " + s.days.back().summary()),
                  ToastKind::Info);
        } else {
            Toast("A day passes (set up a calendar note to track the date)", ToastKind::Info);
        }
    }
}

} // namespace wp

using namespace wp;

std::string FormatGameDate(const std::string& stored) {
    WorldPageState& s = state();
    loadCalendar(s);
    if (!s.calendar.valid() || dnd::trim(stored).empty()) return stored;
    return dnd::formatGameTime(dnd::gameTimeFromString(stored, s.calendar), s.calendar);
}

void OpenCalendarEditor(int tab) {
    state().editCalendar = true;
    state().calendarEditTab = tab;
}

const dnd::Calendar& WorldCalendar() {
    WorldPageState& s = state();
    loadCalendar(s);
    return s.calendar;
}

std::string WorldCalendarPath() {
    WorldPageState& s = state();
    loadCalendar(s);
    return s.calendarPath;
}

dnd::GameTime CampaignGameTime() {
    WorldPageState& s = state();
    loadCalendar(s);
    loadDate(s);
    return s.now;
}

std::string WorldTimelinePath() {
    if (!vaultStore().ready()) return "";
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string calendar = WorldCalendarPath();
    const std::string folder = calendar.find('/') == std::string::npos ? "" : calendar.substr(0, calendar.rfind('/'));
    std::string anywhere;
    for (const auto& n : vault.notes()) {
        if (dnd::toLower(dnd::trim(n.title)) != "timeline" || dnd::isProtectedFolder(n.folder)) continue;
        if (n.folder == folder) return n.path;
        if (anywhere.empty()) anywhere = n.path;
    }
    return anywhere;
}

void StampNewSessionNote(const std::string& path) {
    WorldPageState& s = state();
    loadCalendar(s);
    loadDate(s);
    stampSessionDate(s, path);
}

void DrawSessionTimer() {
    WorldPageState& s = state();
    loadCalendar(s);
    loadDate(s);
    DrawTimer(s);
}

namespace {

void DrawWorldTools(ToolContext& ctx, WorldPageState& s) {
    const float avail = ImGui::GetContentRegionAvail().x;
    const bool twoColumns = avail > ImGui::GetFontSize() * 56;
    const float left = twoColumns ? (avail - ImGui::GetStyle().ItemSpacing.x) * 0.55f : avail;
    ImGui::BeginChild("##world_left", ImVec2(left, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("encounters", "Random encounter", ICON_FA_DRAGON);
    DrawEncounters(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("weather", "Weather", ICON_FA_CLOUD_SUN);
    DrawWeather(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("travel", "Travel", ICON_FA_ROUTE);
    DrawTravel(ctx, s);
    ui::EndCard();
    ImGui::EndChild();
    if (twoColumns) ImGui::SameLine();
    ImGui::BeginChild("##world_right", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("clock", "Calendar and clock", ICON_FA_CALENDAR_DAYS);
    DrawClock(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("downtime", "Downtime", ICON_FA_HAMMER);
    DrawDowntime(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("names", "Names, hooks and rumors", ICON_FA_SIGNATURE);
    DrawNames(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("oddities", "Wild magic and trinkets", ICON_FA_WAND_SPARKLES);
    DrawOddities(ctx, s);
    ui::EndCard();
    ImGui::EndChild();
}

} // namespace

void DrawWorldPage(ToolContext& ctx) {
    WorldPageState& s = state();
    DrawRouteWindow(ctx, s);
    if (!ImGui::BeginTabBar("##world_tabs")) return;
    const bool iconsOnly =
        !ui::TabNamesFit({ICON_FA_DICE "  Tools", ICON_FA_CALENDAR_DAYS "  Calendar", ICON_FA_MAP "  Maps"});
    // The Campaign page's timeline strip opens Calendar > Timeline (#449); the clock card's button, Calendar.
    if (TakeWorldTimelineRequest()) {
        s.showCalendarTab = true;
        s.calendarSub = 3;
    }
    static bool screenshotCalendar = std::getenv("DND_CALENDAR_SUB") != nullptr;
    const bool showCalendar = s.showCalendarTab || screenshotCalendar;
    s.showCalendarTab = screenshotCalendar = false;
    if (ui::TabItem(ICON_FA_DICE, "Tools", "tools", iconsOnly)) {
        DrawWorldTools(ctx, s);
        ImGui::EndTabItem();
    }
    if (ui::TabItem(ICON_FA_CALENDAR_DAYS, "Calendar", "calendar", iconsOnly,
                    showCalendar ? ImGuiTabItemFlags_SetSelected : 0)) {
        DrawCalendarTab(ctx, s); // the month, the year, the agenda and the world timeline (#449)
        ImGui::EndTabItem();
    }
    static bool showMaps = std::getenv("DND_MAP_EDIT") != nullptr; // screenshots of the Maps tab (#448)
    if (ui::TabItem(ICON_FA_MAP, "Maps", "maps", iconsOnly, showMaps ? ImGuiTabItemFlags_SetSelected : 0)) {
        showMaps = false;
        DrawWorldMaps(ctx);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void DemoWorld(ToolContext& ctx) {
    WorldPageState& s = state();
    std::vector<std::string> none;
    s.biome = 4; // forest
    GenerateEncounter(ctx, s, none);
    s.climate = 2;
    s.season = 2;
    for (int i = 0; i < 3; ++i)
        s.days.push_back(s.days.empty() ? dnd::startWeather("Tropical", "Monsoon", ctx.rng)
                                        : dnd::nextWeather(s.days.back(), "Tropical", "Monsoon", ctx.rng));
    s.names.push_back({"Tavern", dnd::tavernName(s.lists, ctx.rng), true});
    s.names.push_back({"Rumor", s.lists.pick("rumor", ctx.rng), false});
    s.hook = dnd::plotHook(s.lists, ctx.rng);
    s.hasHook = true;
    RollOddity(ctx, s, "Wild Magic Surge");
    RollOddity(ctx, s, "Trinkets");
}

} // namespace MyApp
