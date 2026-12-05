// World page: random encounters (region / biome / difficulty, your own tables first), weather
// day to day, wild magic and trinkets, names, plot hooks and rumors.

#include "core/calendar.h"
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

namespace MyApp {

namespace {

struct LockedGroup {
    dnd::EncounterGroup group;
    bool locked = false;
};

struct NamedResult {
    std::string label, value;
    bool locked = false;
};

struct WorldPageState {
    bool loaded = false;
    dnd::WorldLists lists;
    std::map<std::string, std::string> regionBiomes; // region -> biome (saved)
    // Encounters
    int region = 0; // 0 = none, else index + 1 into regions
    int biome = 0;  // 0 = any, else index + 1 into kBiomes
    int difficulty = 1;
    int manualSize = 4, manualLevel = 3;
    std::vector<LockedGroup> groups;
    std::optional<dnd::DifficultyResult> rating;
    std::optional<dnd::TableRollResult> tableResult; // from your own encounter table
    // Weather
    int climate = 0;
    int season = 0;
    std::vector<dnd::Weather> days; // newest last
    // Names & hooks
    std::vector<NamedResult> names;
    dnd::PlotHook hook;
    std::array<bool, 3> hookLocks{};
    bool hasHook = false;
    std::string rumor;
    // Wild magic & trinkets
    std::vector<std::string> oddities;
    // Calendar & clock (date stored per campaign in Campaign.md)
    dnd::Calendar calendar;
    std::string calendarPath; // vault note
    int calendarFor = -1;     // vault generation
    dnd::GameTime now;
    int dateFor = -1; // campaign generation
    bool autoSeason = true;
    bool editCalendar = false;
    std::vector<std::string> weekdayEdit;
    bool timerRunning = false;
    double timerStartedAt = 0, timerElapsed = 0;
    bool sessionStarted = false;
    dnd::GameTime sessionStart;
    struct Reminder {
        std::string label;
        long long ends; // minutes since year 1
    };
    std::vector<Reminder> reminders;
    std::string reminderLabel;
    int reminderMinutes = 60;
    int setYear = 1, setMonth = 0, setDay = 1, setHour = 8;
    // Timeline: events in the calendar note's "## Events" section (the world's), the campaign's
    // schedule ("DnD Toolbox/Schedule.md": faction moves, plot events) and quest deadlines (Quests.md).
    std::vector<dnd::WorldEvent> events;
    std::vector<dnd::WorldEvent> schedule, deadlines;
    std::string scheduleKey; // campaign folder + vault generation they were read for
    bool eventForCampaign = true;
    // Downtime ("DnD Toolbox/Downtime.md"); the party's downtime switch is saved in Campaign.md.
    std::vector<dnd::DowntimeProject> downtime;
    std::string downtimeKey;
    bool inDowntime = false;
    dnd::DowntimeProject draft;
    int draftActivity = 0, draftCharacter = 0, draftScrollLevel = 1;
    bool draftReady = false; // the draft holds its activity's days and cost
    std::string craftQuery;  // Crafting: the item search
    std::string craftItem;   // the picked item's name
    int crafters = 1;
    bool askEvent = false;
    dnd::WorldEvent eventDraft;
    bool eventYearly = true;
    // Travel
    float miles = 24;
    int pace = 1;
    int vehicle = 0;
    bool difficult = false;
    float hoursPerDay = 8;
};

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
    std::string error;
    if (dnd::writeFileAtomic(vault.absolutePath(rel), note.serialize(), &error)) {
        vaultStore().refreshSoon();
        Toast("Created " + rel, ToastKind::Success);
    } else {
        Toast("Couldn't create the note: " + error, ToastKind::Error);
    }
}

void SaveButton(const char* id, const std::string& title, const std::vector<std::string>& lines) {
    if (!vaultStore().ready()) return;
    ImGui::SameLine();
    ImGui::PushID(id);
    if (ui::IconButton(ICON_FA_FILE_CIRCLE_PLUS, ("Save as a note in " + LayoutFolder("generated")).c_str()))
        SaveNote(title, lines);
    ImGui::PopID();
}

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
        if (ImGui::Selectable("No region", s.region == 0)) s.region = 0;
        for (int i = 0; i < static_cast<int>(regionList.size()); ++i)
            if (ImGui::Selectable(regionList[static_cast<std::size_t>(i)].c_str(), s.region == i + 1)) s.region = i + 1;
        ImGui::EndCombo();
    }
    ui::Tooltip("Regions are notes tagged #region; each maps to a biome");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    const std::string biome = currentBiome(s, regionList);
    if (ImGui::BeginCombo("##biome", biome.empty() ? "Any biome" : biome.c_str())) {
        if (s.region == 0 && ImGui::Selectable("Any biome", s.biome == 0)) s.biome = 0;
        for (int i = 0; i < static_cast<int>(dnd::kBiomes.size()); ++i)
            if (ImGui::Selectable(dnd::kBiomes[static_cast<std::size_t>(i)],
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
    ImGui::SameLine();
    const auto names = dnd::difficultyNames(settings().rulesEdition);
    std::vector<const char*> labels;
    labels.reserve(names.size());
    for (const auto& n : names) labels.push_back(n.c_str());
    s.difficulty = std::clamp(s.difficulty, 0, static_cast<int>(labels.size()) - 1);
    ui::SegmentedControl("enc_diff", labels.data(), static_cast<int>(labels.size()), &s.difficulty);
    if (!campaigns().active() || campaigns().party.empty()) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::InputInt("PCs", &s.manualSize);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::InputInt("level", &s.manualLevel);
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
    if (ImGui::Button(ICON_FA_KHANDA "  Send to the tracker")) {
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
        if (ImGui::Button("Restart")) s.days.clear();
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
    if (ImGui::Button(ICON_FA_GEM "  Trinket")) RollOddity(ctx, s, "Trinkets");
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
    if (ImGui::Button(ICON_FA_BEER_MUG_EMPTY "  Tavern")) add("Tavern", dnd::tavernName(s.lists, ctx.rng));
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_STORE "  Shop"))
        add("Shop", dnd::generateShopName(static_cast<dnd::ShopKind>(ctx.rng.uniform(0, 6)), ctx.rng));
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_CITY "  Settlement")) add("Settlement", dnd::settlementName(s.lists, ctx.rng));
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_COMMENTS "  Rumor")) add("Rumor", s.lists.pick("rumor", ctx.rng));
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
    if (ImGui::Button(ICON_FA_DICE "  Hook")) {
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

// ---- Calendar & clock ---------------------------------------------------------------------------

// Finds and parses the world calendar note (a note called "...Calendar" with a months list).
void loadCalendar(WorldPageState& s) {
    if (!vaultStore().ready() || s.calendarFor == vaultStore().index().generation()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    s.calendarFor = vault.generation();
    s.calendar = {};
    s.calendarPath.clear();
    s.events.clear();
    for (const auto& n : vault.notes()) {
        if (!dnd::containsIgnoreCase(n.title, "calendar") || dnd::isProtectedFolder(n.folder)) continue;
        if (const auto text = vault.text(n.path)) {
            auto c = dnd::parseCalendarNote(*text);
            if (c.valid()) {
                s.events = dnd::parseCalendarEvents(*text, c);
                s.calendar = std::move(c);
                s.calendarPath = n.path;
                s.dateFor = -1; // re-read the campaign date against this calendar (and sync the season)
                break;
            }
        }
    }
}

void syncSeason(WorldPageState& s) {
    if (!s.autoSeason || !s.calendar.valid()) return;
    const std::string season = dnd::seasonOf(s.now, s.calendar);
    const auto& list = seasons();
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i] == season) s.season = static_cast<int>(i);
}

void loadDate(WorldPageState& s) {
    CampaignStore& camp = campaigns();
    const int gen = camp.active() ? camp.generation : -2;
    if (s.dateFor == gen) return;
    s.dateFor = gen;
    s.now = camp.active() ? dnd::gameTimeFromString(camp.campaign->property("game-date"), s.calendar) : dnd::GameTime{};
    syncSeason(s);
    // The saved weather ("climate|t,w,p,f").
    if (camp.active()) {
        const std::string saved = camp.campaign->property("weather");
        if (const auto bar = saved.find('|'); bar != std::string::npos)
            if (const auto w = dnd::weatherFromString(saved.substr(bar + 1));
                w && (s.days.empty() || dnd::weatherToString(s.days.back()) != saved.substr(bar + 1))) {
                s.climate = std::clamp(std::atoi(saved.c_str()), 0, static_cast<int>(dnd::kClimates.size()) - 1);
                s.days = {*w};
            }
    }
}

void saveDate(const WorldPageState& s) {
    if (!campaigns().active()) return;
    campaigns().campaign->setProperty("game-date", dnd::gameTimeToString(s.now));
    // Today's weather and climate come back with the date.
    if (!s.days.empty())
        campaigns().campaign->setProperty("weather",
                                          std::to_string(s.climate) + "|" + dnd::weatherToString(s.days.back()));
}

std::string schedulePath() { return campaigns().campaign->dataDir() + "/Schedule.md"; }

// The campaign's schedule and its quests' deadlines, re-read when the vault or campaign changes.
std::string downtimePath() { return campaigns().campaign->dataDir() + "/Downtime.md"; }

void loadDowntime(WorldPageState& s) {
    if (!campaigns().active()) {
        s.downtime.clear();
        s.downtimeKey.clear();
        return;
    }
    const std::string key = campaigns().campaign->folder() + "|" + std::to_string(campaigns().generation);
    if (key == s.downtimeKey) return;
    s.downtimeKey = key;
    const auto text = dnd::readFile(downtimePath());
    s.downtime = text ? dnd::parseDowntime(*text) : std::vector<dnd::DowntimeProject>{};
    s.inDowntime = campaigns().campaign->property("downtime") == "on";
}

void saveDowntime(const WorldPageState& s) {
    std::string error;
    if (!dnd::writeFileAtomic(downtimePath(), dnd::downtimeText(s.downtime, campaigns().campaign->name()), &error))
        Toast("Couldn't save the downtime projects: " + error, ToastKind::Error);
}

// A project just finished: a toast, its item into the character's inventory; returns the session-log line.
std::string finishProject(const dnd::DowntimeProject& p) {
    const std::string what = p.activity + (p.detail.empty() ? "" : " (" + p.detail + ")");
    Toast(ICON_FA_HAMMER "  " + p.character + " finished " + what, ToastKind::Success);
    if (!p.item.empty())
        WithCharacter(p.character, [&p](dnd::Character& c) {
            dnd::CharacterItem item{p.item, 1,  0,  false, false, "", 0,  false, std::nullopt,
                                    "",     "", "", "",    "",    "", "", 0,     false};
            item.notes = "Made in downtime";
            c.items.push_back(item);
            return true;
        });
    return "- " + p.character + " finished " + what +
           (p.item.empty() ? "" : " (" + p.item + " added to their inventory)");
}

// Works the projects for `days` days; finished ones give a toast, a session-log line and their item.
void workDowntimeDays(WorldPageState& s, int days) {
    loadDowntime(s);
    const auto finished = dnd::workDowntime(s.downtime, days);
    if (s.downtime.empty()) return;
    std::vector<std::string> lines;
    for (const std::size_t i : finished) lines.push_back(finishProject(s.downtime[i]));
    saveDowntime(s);
    if (!lines.empty()) AppendToSession("Downtime", lines);
}

void loadSchedule(WorldPageState& s) {
    if (!campaigns().active() || !vaultStore().ready() || !s.calendar.valid()) {
        s.schedule.clear();
        s.deadlines.clear();
        s.scheduleKey.clear();
        return;
    }
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string key =
        campaigns().campaign->folder() + "|" + std::to_string(vault.generation()) + "|" + std::to_string(s.calendarFor);
    if (key == s.scheduleKey) return;
    s.scheduleKey = key;
    const auto text = dnd::readFile(schedulePath());
    s.schedule = text ? dnd::parseCalendarEvents(*text, s.calendar) : std::vector<dnd::WorldEvent>{};
    s.deadlines.clear();
    if (const auto quests = vault.text(campaigns().campaign->folder() + "/Quests.md"))
        for (const auto& q : dnd::parseQuestLog(*quests).quests)
            if (q.status != "done" && q.status != "failed")
                if (auto d = dnd::questDeadline(q.title, q.notes, s.calendar)) s.deadlines.push_back(*d);
}

// Moves the clock; rolls the weather for every new day and ends reminders that ran out.
void advanceClock(ToolContext& ctx, WorldPageState& s, long long minutes) {
    if (!s.calendar.valid() || minutes <= 0) return;
    const long long before = dnd::toMinutes(s.now, s.calendar);
    const dnd::GameTime from = s.now;
    s.now = dnd::advance(s.now, minutes, s.calendar);
    // Events that passed: the world's, the campaign's schedule and quest deadlines (as warnings); each
    // also goes to the session log.
    loadSchedule(s);
    std::vector<std::string> logged;
    const auto passed = [&](const std::vector<dnd::WorldEvent>& list, const char* icon, ToastKind kind) {
        for (const auto& e : dnd::eventsPassed(list, from, s.now, s.calendar)) {
            const std::string when = dnd::formatEventDate(e, s.calendar);
            Toast(std::string(icon) + "  " + e.text + " (" + when + ")", kind);
            logged.push_back("- " + when + ": " + e.text);
        }
    };
    passed(s.events, ICON_FA_FLAG, ToastKind::Info);
    passed(s.schedule, ICON_FA_CHESS_KNIGHT, ToastKind::Info);
    passed(s.deadlines, ICON_FA_HOURGLASS_END, ToastKind::Warning);
    if (!logged.empty() && campaigns().active()) AppendToSession("Calendar events", logged);
    const long long after = before + minutes;
    syncSeason(s);
    const long long newDays = after / 1440 - before / 1440;
    loadDowntime(s);
    if (newDays > 0 && s.inDowntime && campaigns().active()) workDowntimeDays(s, static_cast<int>(newDays));
    if (newDays > 0) { // every new day rolls the weather
        const std::string climate = dnd::kClimates[static_cast<std::size_t>(s.climate)];
        const std::string season =
            seasons()[static_cast<std::size_t>(std::clamp(s.season, 0, static_cast<int>(seasons().size()) - 1))];
        if (s.days.empty()) s.days.push_back(dnd::startWeather(climate, season, ctx.rng));
        for (long long d = 0; d < std::min<long long>(newDays, 14); ++d) {
            s.days.push_back(dnd::nextWeather(s.days.back(), climate, season, ctx.rng));
            if (s.days.size() > 14) s.days.erase(s.days.begin());
        }
    }
    for (auto it = s.reminders.begin(); it != s.reminders.end();) {
        if (it->ends <= after) {
            Toast(ICON_FA_HOURGLASS_END "  " + it->label + " has run out", ToastKind::Info);
            it = s.reminders.erase(it);
        } else {
            ++it;
        }
    }
    saveDate(s);
}

std::string clockText(double seconds) {
    const int total = static_cast<int>(seconds);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d:%02d", total / 3600, (total / 60) % 60, total % 60);
    return buffer;
}

std::string todayDate() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
    return buffer;
}

// Writes play time and the in-game dates to today's session note (properties + a summary).
void WriteSessionNote(WorldPageState& s) {
    const double played = s.timerElapsed + (s.timerRunning ? ImGui::GetTime() - s.timerStartedAt : 0.0);
    const std::string start = s.sessionStarted ? dnd::formatGameTime(s.sessionStart, s.calendar) : "";
    const std::string end = dnd::formatGameTime(s.now, s.calendar);
    std::vector<std::string> lines = {"- Played: " + clockText(played)};
    if (!start.empty())
        lines.push_back("- In-game: " + start + " -> " + end);
    else
        lines.push_back("- In-game: " + end);
    // Properties on today's session note, when it exists.
    if (vaultStore().ready())
        for (const auto& sn : CampaignSessions())
            if (sn.date == todayDate()) {
                const dnd::VaultIndex& vault = vaultStore().index();
                if (const auto text = vault.text(sn.path)) {
                    dnd::Note note = dnd::Note::parse(*text);
                    if (s.sessionStarted) note.set("game-date-start", dnd::gameTimeToString(s.sessionStart));
                    note.set("game-date-end", dnd::gameTimeToString(s.now));
                    dnd::writeFileAtomic(vault.absolutePath(sn.path), note.serialize());
                }
            }
    AppendToSession("Session clock", lines);
}

void DrawCalendarEditor(WorldPageState& s) {
    if (s.editCalendar) {
        s.weekdayEdit = s.calendar.weekdays;
        if (s.weekdayEdit.empty()) s.weekdayEdit.resize(7);
        ImGui::OpenPopup("Weekday names");
        s.editCalendar = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Weekday names", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextColored(palette().textMuted, "Saved into the \"Days\" list of %s", s.calendarPath.c_str());
    for (std::size_t i = 0; i < s.weekdayEdit.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        ImGui::InputTextWithHint("##day", ("Day " + std::to_string(i + 1)).c_str(), &s.weekdayEdit[i]);
        ImGui::PopID();
    }
    if (ui::PrimaryButton("Save to the calendar note")) {
        const dnd::VaultIndex& vault = vaultStore().index();
        if (const auto text = vault.text(s.calendarPath)) {
            std::string error;
            if (dnd::writeFileAtomic(vault.absolutePath(s.calendarPath),
                                     dnd::calendarNoteWithWeekdays(*text, s.weekdayEdit), &error)) {
                vaultStore().refreshSoon();
                s.calendar.weekdays = s.weekdayEdit;
                Toast("Saved the weekday names", ToastKind::Success);
            } else {
                Toast("Couldn't save: " + error, ToastKind::Error);
            }
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void DrawEventEditor(WorldPageState& s) {
    if (s.askEvent) {
        ImGui::OpenPopup("Add event");
        s.askEvent = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Add event", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    dnd::WorldEvent& e = s.eventDraft;
    const bool campaign = campaigns().active();
    if (campaign) {
        static const char* const kTargets[] = {"This campaign", "The world calendar"};
        int target = s.eventForCampaign ? 0 : 1;
        if (ui::SegmentedControl("##evtarget", kTargets, 2, &target)) s.eventForCampaign = target == 0;
    }
    const bool toCampaign = campaign && s.eventForCampaign;
    ImGui::TextColored(palette().textMuted, "%s",
                       toCampaign
                           ? "Saved into the campaign's DnD Toolbox/Schedule.md (only this campaign)"
                           : ("Saved into the \"Events\" list of " + s.calendarPath + " (every campaign)").c_str());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##text", "Festival of Light, the ritual completes...", &e.text);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    const int months = static_cast<int>(s.calendar.months.size());
    e.month = std::clamp(e.month, 0, std::max(0, months - 1));
    if (ImGui::BeginCombo("##month", months ? s.calendar.months[static_cast<std::size_t>(e.month)].name.c_str() : "")) {
        for (int m = 0; m < months; ++m)
            if (ImGui::Selectable(s.calendar.months[static_cast<std::size_t>(m)].name.c_str(), m == e.month))
                e.month = m;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputInt("day", &e.day);
    const int monthDays = months ? s.calendar.months[static_cast<std::size_t>(e.month)].days : 1;
    e.day = std::clamp(e.day, 1, std::max(1, monthDays));
    ImGui::Checkbox("Every year", &s.eventYearly);
    if (!s.eventYearly) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (e.year <= 0) e.year = s.now.year;
        ImGui::InputInt("year", &e.year);
        e.year = std::max(1, e.year);
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(dnd::trim(e.text).empty());
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Add to the calendar")) {
        dnd::WorldEvent event = e;
        event.text = dnd::trim(event.text);
        if (s.eventYearly) event.year = 0;
        const dnd::VaultIndex& vault = vaultStore().index();
        if (toCampaign) {
            const std::string path = schedulePath();
            std::string current = dnd::readFile(path).value_or(
                "# Schedule\n\nThe campaign's planned events (faction moves, plot events), one per line: "
                "\"- Month day, year: what happens\" (leave out the year for every year).\n");
            std::string error;
            if (dnd::writeFileAtomic(path, dnd::calendarNoteWithEvent(current, event, s.calendar), &error)) {
                s.schedule.push_back(event);
                Toast("Added " + event.text + " on " + dnd::formatEventDate(event, s.calendar), ToastKind::Success);
            } else {
                Toast("Couldn't save: " + error, ToastKind::Error);
            }
        } else if (const auto text = vault.text(s.calendarPath)) {
            std::string error;
            if (dnd::writeFileAtomic(vault.absolutePath(s.calendarPath),
                                     dnd::calendarNoteWithEvent(*text, event, s.calendar), &error)) {
                s.events.push_back(event);
                vaultStore().refreshSoon();
                Toast("Added " + event.text + " on " + dnd::formatEventDate(event, s.calendar), ToastKind::Success);
            } else {
                Toast("Couldn't save: " + error, ToastKind::Error);
            }
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Session timer: play time, plus the in-game dates it covered for the session note.
void DrawTimer(WorldPageState& s) {
    ImGui::Spacing();
    ui::SectionLabel("Session timer");
    const double elapsed = s.timerElapsed + (s.timerRunning ? ImGui::GetTime() - s.timerStartedAt : 0.0);
    {
        ScopedFont font(fonts().heading, 1.1f);
        ImGui::TextUnformatted(clockText(elapsed).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button(s.timerRunning ? ICON_FA_PAUSE "  Pause" : ICON_FA_PLAY "  Start")) {
        if (s.timerRunning) {
            s.timerElapsed += ImGui::GetTime() - s.timerStartedAt;
        } else {
            s.timerStartedAt = ImGui::GetTime();
            if (!s.sessionStarted) {
                s.sessionStart = s.now;
                s.sessionStarted = true;
            }
        }
        s.timerRunning = !s.timerRunning;
    }
    ui::FlowSameLine(ui::ButtonWidth("Reset"));
    if (ImGui::Button("Reset")) {
        s.timerRunning = false;
        s.timerElapsed = 0;
        s.sessionStarted = false;
    }
    if (campaigns().active()) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FEATHER_POINTED "  Write to session note"));
        if (ImGui::Button(ICON_FA_FEATHER_POINTED "  Write to session note")) WriteSessionNote(s);
        ui::Tooltip("Adds play time and the in-game dates to today's session note (and its properties)");
    }
}

void DrawClock(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    loadCalendar(s);
    loadDate(s);
    if (!s.calendar.valid()) {
        ImGui::TextWrapped(
            "No calendar note found. Add a note called \"Calendar\" with \"## Months\" (a numbered list) to "
            "your vault, like Sagar's Celecian Calendar.");
        return;
    }
    if (!campaigns().active()) ui::WrapText(p.warning, "Open a campaign to keep its date (each campaign has its own).");
    {
        ScopedFont font(fonts().heading, 1.2f);
        ImGui::TextUnformatted(dnd::formatGameTime(s.now, s.calendar).c_str());
    }
    const std::string season = dnd::seasonOf(s.now, s.calendar);
    ImGui::TextColored(p.textMuted, "%s%s%s", s.calendar.name.c_str(), season.empty() ? "" : " - ", season.c_str());
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_PEN, "Name the weekdays")) s.editCalendar = true;
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_CALENDAR_DAYS, "Set the date")) {
        s.setYear = s.now.year;
        s.setMonth = s.now.month;
        s.setDay = s.now.day;
        s.setHour = s.now.minute / 60;
        ImGui::OpenPopup("set_date");
    }
    if (ImGui::BeginPopup("set_date")) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::InputInt("Year", &s.setYear);
        std::vector<const char*> months;
        months.reserve(s.calendar.months.size());
        for (const auto& m : s.calendar.months) months.push_back(m.name.c_str());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
        ImGui::Combo("Month", &s.setMonth, months.data(), static_cast<int>(months.size()));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::InputInt("Day", &s.setDay);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::InputInt("Hour", &s.setHour);
        s.setYear = std::max(1, s.setYear);
        s.setDay = std::clamp(s.setDay, 1, s.calendar.months[static_cast<std::size_t>(s.setMonth)].days);
        s.setHour = std::clamp(s.setHour, 0, 23);
        if (ui::PrimaryButton("Set")) {
            s.now = {s.setYear, s.setMonth, s.setDay, s.setHour * 60};
            syncSeason(s);
            saveDate(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // Advance.
    struct Step {
        const char* label;
        long long minutes;
        const char* tip;
    };
    static const Step steps[] = {{"+10 min", 10, "10 minutes"},
                                 {"+1 h", 60, "1 hour"},
                                 {ICON_FA_MUG_HOT " Short rest", 60, "Short rest: 1 hour"},
                                 {ICON_FA_BED " Long rest", 8 * 60, "Long rest: 8 hours"},
                                 {"+1 day", 1440, "1 day"}};
    for (std::size_t i = 0; i < std::size(steps); ++i) {
        if (i) ImGui::SameLine();
        if (ImGui::Button(steps[i].label)) advanceClock(ctx, s, steps[i].minutes);
        ui::Tooltip(steps[i].tip);
    }
    ImGui::Checkbox("Weather follows the season", &s.autoSeason);

    DrawTimer(s);

    // Reminders.
    ImGui::Spacing();
    ui::SectionLabel("Reminders (in-game time)");
    static const std::pair<const char*, int> presets[] = {
        {"Torch", 60}, {"Light spell", 60}, {"Short rest", 60}, {"Long rest", 480}, {"Rations", 1440}};
    for (std::size_t i = 0; i < std::size(presets); ++i) {
        if (i) ImGui::SameLine();
        if (ImGui::SmallButton(presets[i].first))
            s.reminders.push_back({presets[i].first, dnd::toMinutes(s.now, s.calendar) + presets[i].second});
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    ImGui::InputTextWithHint("##rem", "Custom, e.g. Bless", &s.reminderLabel);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::InputInt("min", &s.reminderMinutes);
    s.reminderMinutes = std::clamp(s.reminderMinutes, 1, 60 * 24 * 30);
    ImGui::SameLine();
    ImGui::BeginDisabled(dnd::trim(s.reminderLabel).empty());
    if (ui::SmallIconButton(ICON_FA_PLUS, "##addrem")) {
        s.reminders.push_back({dnd::trim(s.reminderLabel), dnd::toMinutes(s.now, s.calendar) + s.reminderMinutes});
        s.reminderLabel.clear();
    }
    ImGui::EndDisabled();
    const long long nowMin = dnd::toMinutes(s.now, s.calendar);
    int remove = -1;
    for (std::size_t i = 0; i < s.reminders.size(); ++i) {
        const auto& r = s.reminders[i];
        ImGui::PushID(static_cast<int>(i));
        const long long left = r.ends - nowMin;
        ImGui::Text("%s", r.label.c_str());
        ImGui::SameLine();
        ImGui::TextColored(left <= 10 ? p.warning : p.textMuted, "%lld h %02lld min left", left / 60, left % 60);
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##remove")) remove = static_cast<int>(i);
        ImGui::PopID();
    }
    if (remove >= 0) s.reminders.erase(s.reminders.begin() + remove);

    // Timeline.
    ImGui::Spacing();
    ui::SectionLabel("Upcoming events (next 30 days)");
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_PLUS, "##addevent")) {
        s.eventDraft = {0, s.now.month, s.now.day, ""};
        s.eventYearly = true;
        s.askEvent = true;
    }
    ui::Tooltip("Add an event: to the campaign's schedule (faction moves, plot events) or the world calendar "
                "(festivals). Quest deadlines come from a \"Deadline: Celis 20, 3\" line in a quest.");
    loadSchedule(s);
    struct Upcoming {
        int days;
        dnd::WorldEvent event;
        const char* icon;
        const char* tip;
    };
    std::vector<Upcoming> upcoming;
    const auto add = [&](const std::vector<dnd::WorldEvent>& list, const char* icon, const char* tip) {
        for (const auto& [days, e] : dnd::upcomingEvents(list, s.now, 30, s.calendar))
            upcoming.push_back({days, e, icon, tip});
    };
    add(s.events, ICON_FA_FLAG, "World calendar");
    add(s.schedule, ICON_FA_CHESS_KNIGHT, "Campaign schedule");
    add(s.deadlines, ICON_FA_HOURGLASS_END, "Quest deadline");
    std::stable_sort(upcoming.begin(), upcoming.end(),
                     [](const Upcoming& a, const Upcoming& b) { return a.days < b.days; });
    if (upcoming.empty())
        ImGui::TextColored(p.textMuted, s.events.empty() && s.schedule.empty() && s.deadlines.empty()
                                            ? "No events yet: add faction moves, festivals or plot events with +."
                                            : "Nothing in the next 30 days.");
    for (const auto& u : upcoming) {
        ImGui::PushID(&u);
        ImGui::TextColored(u.icon == std::string(ICON_FA_HOURGLASS_END) ? p.warning : p.textMuted, "%s", u.icon);
        ui::Tooltip(u.tip);
        ImGui::SameLine();
        ImGui::TextColored(
            u.days == 0 ? p.accent : p.textMuted, "%s",
            u.days == 0 ? "Today" : (u.days == 1 ? "Tomorrow" : ("In " + std::to_string(u.days) + " days")).c_str());
        ImGui::SameLine();
        ImGui::Text("%s: %s", dnd::formatEventDate(u.event, s.calendar).c_str(), u.event.text.c_str());
        ImGui::PopID();
    }
    DrawEventEditor(s);
    DrawCalendarEditor(s);
}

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
    ImGui::InputInt("crafters", &s.crafters);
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
            if (ImGui::Selectable((e->name + "  (" + e->subtitle + ")##" + e->key()).c_str())) {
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
    if (ImGui::Button("+1 day")) pass(1);
    ui::Tooltip("A day of downtime passes on the clock, and every project gets a day of work");
    ImGui::SameLine();
    if (ImGui::Button("+1 workweek")) pass(5);
    ui::Tooltip("Five days of downtime (Xanathar's workweek)");
    ImGui::EndDisabled();

    // The projects.
    int remove = -1;
    bool changed = false;
    if (s.downtime.empty()) ImGui::TextColored(p.textMuted, "No projects yet: add one below.");
    for (std::size_t i = 0; i < s.downtime.size(); ++i) {
        auto& d = s.downtime[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(d.done() ? p.success : p.text, "%s", d.character.c_str());
        ImGui::SameLine();
        ImGui::TextUnformatted((d.activity + (d.detail.empty() ? "" : ": " + d.detail)).c_str());
        const float buttons =
            ImGui::GetFrameHeight() * 3 + ImGui::CalcTextSize("Pay 100000 gp").x + ImGui::GetStyle().ItemSpacing.x * 4;
        ImGui::ProgressBar(static_cast<float>(d.daysDone) / static_cast<float>(std::max(1, d.daysNeeded)),
                           ImVec2(ImGui::GetContentRegionAvail().x - buttons, 0),
                           (std::to_string(d.daysDone) + " / " + std::to_string(d.daysNeeded) + " days").c_str());
        ImGui::SameLine();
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
        ImGui::PopID();
    }
    if (remove >= 0) {
        s.downtime.erase(s.downtime.begin() + remove);
        changed = true;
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
                if (ImGui::Selectable(names[static_cast<std::size_t>(k)].c_str(), k == s.draftCharacter))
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
                if (ImGui::Selectable(activities[static_cast<std::size_t>(k)].name, k == s.draftActivity)) apply(k);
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
        ImGui::InputInt("days", &s.draft.daysNeeded);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::InputInt("gp", &s.draft.cost, 5, 50);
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
    if (changed) saveDowntime(s);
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
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::InputFloat("miles", &s.miles, 1, 10, "%.1f");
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

} // namespace

std::string FormatGameDate(const std::string& stored) {
    WorldPageState& s = state();
    loadCalendar(s);
    if (!s.calendar.valid() || dnd::trim(stored).empty()) return stored;
    return dnd::formatGameTime(dnd::gameTimeFromString(stored, s.calendar), s.calendar);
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
    if (ImGui::BeginTabItem(ICON_FA_DICE "  Tools")) {
        DrawWorldTools(ctx, s);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(ICON_FA_MAP "  Maps")) {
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
