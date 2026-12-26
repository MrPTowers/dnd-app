#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/setup_window.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/tour.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace MyApp {

namespace {
void DrawRecentRolls(ToolContext& ctx) {
    const Palette& p = palette();
    const auto& history = History();
    if (history.empty()) {
        ImGui::TextColored(p.textMuted, "Results from every tool show up here.");
        return;
    }
    const std::size_t shown = std::min<std::size_t>(history.size(), 8);
    for (std::size_t i = 0; i < shown; ++i) {
        const HistoryEntry& e = history[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(p.textMuted, "%s", e.time.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.accent, "%s", e.icon.c_str());
        ImGui::SameLine();
        // One line each, ending in "..." when long; the hover shows it whole.
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
        if (ui::Selectable("##roll", false, 0, ImVec2(width, 0))) ctx.navigate(e.pageId.c_str());
        ui::DrawFittedText(ImGui::GetWindowDrawList(), at, at.x + width, ImGui::GetColorU32(p.text), e.text.c_str());
        ui::Tooltip((e.text + "\n\nClick to open " + e.tool).c_str());
        ImGui::PopID();
    }
}

void DrawDataStatus(ToolContext& ctx) {
    const Palette& p = palette();
    FiveToolsStore& data = ctx.data;
    if (data.hasSpells() || data.hasLoot()) {
        ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK);
        ImGui::SameLine();
        ui::FitText((std::to_string(data.data.spells.size()) + " spells, " +
                     std::to_string(data.hasItems() ? data.data.items->items.size() : 0) + " items and " +
                     std::to_string(data.data.monsters.size()) + " monsters loaded")
                        .c_str());
        ui::Tooltip("Also classes, species, backgrounds, feats, conditions, rules, random tables, and books and "
                    "adventures, from the same 5etools data.");
        return;
    }
    if (data.loading()) {
        ImGui::TextColored(p.textMuted, "Loading %s...", data.step().c_str());
        ImGui::ProgressBar(static_cast<float>(data.progress()) / 100.0f, ImVec2(-FLT_MIN, 0));
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("%s", data.attempted
                                 ? "The 5etools data wasn't found. Monsters, spells, items, character options "
                                   "(classes, species, feats...), the Reference, loot and random tables need it."
                                 : "Monsters, spells, items, character options (classes, species, feats...), the "
                                   "Reference, loot and random tables use 5etools data.");
    ImGui::PopStyleColor();
    if (!data.attempted) {
        if (ui::Button(ICON_FA_DOWNLOAD "  Load data")) data.load();
        ImGui::SameLine();
    }
    if (ui::Button(ICON_FA_GEAR "  Data settings")) ctx.navigate("settings");
}

// Home's tiles: the pinned pages in order (settings().homeTiles, or these defaults).
std::vector<std::string> pinnedTiles(const dnd::Settings& settings) {
    static const char* defaults[] = {"characters", "session", "encounter", "notes", "reference", "campaign",
                                     "world",      "tables",  "dice",      "loot",  "npcs",      "quicktools"};
    std::vector<std::string> out;
    if (settings.homeTiles.empty()) return {std::begin(defaults), std::end(defaults)};
    std::size_t start = 0;
    while (start < settings.homeTiles.size()) {
        const auto comma = std::min(settings.homeTiles.find(',', start), settings.homeTiles.size());
        const std::string id = settings.homeTiles.substr(start, comma - start);
        if (!id.empty() && id != "none") out.push_back(id);
        start = comma + 1;
    }
    return out;
}

void savePinned(ToolContext& ctx, const std::vector<std::string>& ids) {
    std::string text;
    for (const auto& id : ids) text += (text.empty() ? "" : ",") + id;
    ctx.settings.homeTiles = text.empty() ? "none" : text;
    saveSettings();
}

void DrawSharingStatus(ToolContext& ctx) {
    const Palette& p = palette();
    const std::string lan = PlayerSharingBaseUrl();
    const bool cloud = CloudSyncActive();
    if (cloud) {
        ImGui::TextColored(CloudSyncReachable() ? p.success : p.warning, ICON_FA_CLOUD);
        ImGui::SameLine();
        ImGui::TextUnformatted(CloudSyncReachable() ? "Cloud pages are live" : "Cloud pages: can't reach the server");
    }
    if (!lan.empty()) {
        ImGui::TextColored(p.success, ICON_FA_WIFI);
        ImGui::SameLine();
        ImGui::Text("Sharing on the network: %s", lan.c_str());
    }
    if (!cloud && lan.empty()) {
        ImGui::TextColored(p.textMuted, "The players' pages aren't shared.");
        if (ui::Button(ICON_FA_WIFI "  Share on the network")) StartPlayerViewSharing();
    }
    if (ui::Button(ICON_FA_TV "  Player View")) PlayerViewOpen() = !PlayerViewOpen();
    (void)ctx;
}

void DrawHandoutsAndQuests(ToolContext& ctx) {
    const Palette& p = palette();
    const auto& handouts = campaigns().handouts;
    ImGui::Text(ICON_FA_SCROLL "  %d handout%s revealed", static_cast<int>(handouts.size()),
                handouts.size() == 1 ? "" : "s");
    const auto quests = ActiveQuests();
    int shown = 0;
    for (const auto& q : quests) {
        if (shown == 0) ImGui::TextColored(p.textMuted, "Quests");
        if (++shown > 4) break;
        ImGui::BulletText("%s", q.title.c_str());
    }
    if (quests.empty()) ImGui::TextColored(p.textMuted, "No active quests.");
    if (ui::Button(ICON_FA_BOOK_ATLAS "  Campaign")) ctx.navigate("campaign");
    if (!vaultStore().ready()) return;
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_EARTH_AMERICAS "  New world"));
    if (ui::Button(ICON_FA_EARTH_AMERICAS "  New world")) OpenNewWorldDialog();
    ui::Tooltip("Make a new world folder in the vault, with its own calendar, timeline and campaigns");
}

void DrawQuickDice(ToolContext& ctx) {
    static const char* dice[] = {"d4", "d6", "d8", "d10", "d12", "d20", "d100"};
    for (std::size_t i = 0; i < std::size(dice); ++i) {
        if (i > 0) ui::FlowSameLine(ImGui::GetFontSize() * 3, 4);
        if (ui::Button(dice[i], ImVec2(ImGui::GetFontSize() * 3, 0))) QuickRollFormula(ctx, std::string("1") + dice[i]);
    }
    if (ui::Button(ICON_FA_DICE "  Roll a DC")) QuickRollDC(ctx, 2);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_DICE "  Dice Roller"));
    if (ui::Button(ICON_FA_DICE "  Dice Roller")) ctx.navigate("dice");
}

// One tile: icon, name, line; a click opens the page. Pinned tiles can be dragged to reorder them.
void DrawTile(ToolContext& ctx, const PageInfo& page, const ImVec2& size, bool pinned, std::vector<std::string>& order,
              bool& changed) {
    const Palette& p = palette();
    ImGui::PushID(page.id.c_str());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));
    ui::BeginPanel("##tile", size, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    {
        ScopedFont font(fonts().ui, 1.3f);
        ImGui::TextColored(p.accent, "%s", page.icon.c_str());
    }
    ImGui::SameLine();
    {
        ScopedFont font(fonts().heading, 1.1f);
        ImGui::TextUnformatted(page.label.c_str());
    }
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetFrameHeight() - 12);
    ImGui::PushStyleColor(ImGuiCol_Text, pinned ? p.accent : p.textMuted);
    if (ui::SmallIconButton(ICON_FA_THUMBTACK, "##pin")) {
        if (pinned)
            order.erase(std::remove(order.begin(), order.end(), page.id), order.end());
        else
            order.push_back(page.id);
        changed = true;
    }
    ImGui::PopStyleColor();
    ui::Tooltip(pinned ? "Unpin from Home (drag tiles to reorder)" : "Pin to Home");
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("%s", page.subtitle.c_str());
    ImGui::PopStyleColor();
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered() &&
        ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x == 0 &&
        ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).y == 0)
        ctx.navigate(page.id.c_str());
    ui::EndPanel(hovered);
    if (pinned) {
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("HOME_TILE", page.id.c_str(), page.id.size() + 1);
            ImGui::Text("%s %s", page.icon.c_str(), page.label.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("HOME_TILE")) {
                const std::string from(static_cast<const char*>(payload->Data));
                const auto src = std::find(order.begin(), order.end(), from);
                if (src != order.end() && from != page.id) {
                    order.erase(src);
                    order.insert(std::find(order.begin(), order.end(), page.id), from);
                    changed = true;
                }
            }
            ImGui::EndDragDropTarget();
        }
    }
    ImGui::PopID();
}
} // namespace

void DrawHomePage(ToolContext& ctx) {
    const Palette& p = palette();
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float em = ImGui::GetFontSize();

    const std::string combat = EncounterStatusLine();
    if (!combat.empty()) {
        ui::BeginCard("combat_banner");
        ImGui::AlignTextToFramePadding(); // level with the Resume button
        ImGui::TextColored(p.danger, ICON_FA_KHANDA);
        ImGui::SameLine();
        const float resume = ui::ButtonWidth("Resume") + ImGui::GetStyle().ItemSpacing.x;
        ui::FitText("Combat in progress: " + combat, ImGui::GetContentRegionAvail().x - resume);
        ImGui::SameLine();
        if (ui::PrimaryButton("Resume")) ctx.navigate("encounter");
        ui::EndCard();
        ImGui::Spacing();
    }

    if (SetupUnfinished()) {
        ui::BeginCard("setup_card", "Finish setting up", ICON_FA_LIST_CHECK);
        DrawSetupCard();
        ui::EndCard();
        ImGui::Spacing();
    }

    // Tonight: the session, the party and what the table needs at hand.
    const int columns = avail > em * 60 ? 3 : avail > em * 38 ? 2 : 1;
    const float col = (avail - spacing * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    int at = 0;
    // Cards in a row end level: each is padded to the tallest content in its row (measured last frame).
    static std::vector<float> natural;
    const auto card = [&](const char* id, const char* title, const char* icon, const std::function<void()>& body) {
        if (at % columns != 0) ImGui::SameLine();
        ImGui::BeginChild(id, ImVec2(col, 0), ImGuiChildFlags_AutoResizeY);
        ui::BeginCard(id, title, icon);
        const float top = ImGui::GetCursorPosY();
        body();
        if (natural.size() <= static_cast<std::size_t>(at)) natural.resize(static_cast<std::size_t>(at) + 1, 0.0f);
        natural[static_cast<std::size_t>(at)] = ImGui::GetCursorPosY() - top;
        float tallest = 0;
        const int first = at - at % columns;
        for (int i = first; i < first + columns && i < static_cast<int>(natural.size()); ++i)
            tallest = std::max(tallest, natural[static_cast<std::size_t>(i)]);
        if (const float extra = tallest - natural[static_cast<std::size_t>(at)]; extra > 0.5f)
            ImGui::Dummy(ImVec2(0, extra - ImGui::GetStyle().ItemSpacing.y));
        ui::EndCard();
        ImGui::EndChild();
        TourTarget(id, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), true);
        ++at;
    };
    card("tonight", "Tonight", ICON_FA_FEATHER_POINTED, [&] { DrawHomeTonight(ctx); });
    card("party", "Party", ICON_FA_USERS, [&] { DrawHomeParty(ctx); });
    card("dice", "Dice", ICON_FA_DICE_D20, [&] { DrawQuickDice(ctx); });
    card("recent", "Recent rolls", ICON_FA_CLOCK_ROTATE_LEFT, [&] { DrawRecentRolls(ctx); });
    card("sharing", "Players' pages", ICON_FA_TV, [&] { DrawSharingStatus(ctx); });
    card("handouts", "Handouts and quests", ICON_FA_SCROLL, [&] { DrawHandoutsAndQuests(ctx); });
    if (!ctx.data.hasSpells() && !ctx.data.hasLoot())
        card("data", "5etools data", ICON_FA_DATABASE, [&] { DrawDataStatus(ctx); });
    natural.resize(static_cast<std::size_t>(at)); // a card that's gone no longer sets its row's height

    // Pinned tiles (drag to reorder), then the rest to pin.
    ImGui::Spacing();
    ui::SectionLabel("Pinned");
    const auto pages = ListedPages();
    std::vector<std::string> order = pinnedTiles(ctx.settings);
    order.erase(std::remove_if(order.begin(), order.end(),
                               [&](const std::string& id) {
                                   return id == "home" || std::none_of(pages.begin(), pages.end(),
                                                                       [&](const PageInfo& pg) { return pg.id == id; });
                               }),
                order.end());
    bool changed = false;
    const std::vector<std::string> drawn = order; // reordering while drawing must not skip tiles
    const int tileColumns = std::max(1, static_cast<int>(avail / (em * 15)));
    const ImVec2 tileSize((avail - spacing * static_cast<float>(tileColumns - 1)) / static_cast<float>(tileColumns),
                          em * 6.4f);
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        const auto page =
            std::find_if(pages.begin(), pages.end(), [&](const PageInfo& pg) { return pg.id == drawn[i]; });
        if (i % static_cast<std::size_t>(tileColumns) != 0) ImGui::SameLine();
        DrawTile(ctx, *page, tileSize, true, order, changed);
    }
    if (drawn.empty()) ui::WrapText(p.textMuted, "Nothing pinned: pin pages from the list below.");
    std::vector<PageInfo> rest;
    for (const auto& pg : pages)
        if (pg.id != "home" && std::find(drawn.begin(), drawn.end(), pg.id) == drawn.end()) rest.push_back(pg);
    if (!rest.empty() && ImGui::CollapsingHeader(("More pages (" + std::to_string(rest.size()) + ")").c_str())) {
        for (std::size_t i = 0; i < rest.size(); ++i) {
            if (i % static_cast<std::size_t>(tileColumns) != 0) ImGui::SameLine();
            DrawTile(ctx, rest[i], tileSize, false, order, changed);
        }
    }
    if (changed) savePinned(ctx, order);
}

} // namespace MyApp
