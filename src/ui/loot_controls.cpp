// Loot page: the controls (presets, the DMG and budget settings, magic item weights, sources, pinned blocks, prices).

#include "ui/loot_page_internal.h"

#include "core/character.h"
#include "core/homebrew.h"
#include "core/loot_custom.h"
#include "core/note.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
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
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace MyApp::loot {

// ---- Controls ---------------------------------------------------------------------------------

// A 12-em slider with its label, for wrapping rows of them (#406).
float SliderRowWidth(const char* label) {
    return ImGui::GetFontSize() * 12 + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label).x;
}

// Slider for a multiplier stored as a factor, shown as a percentage.
bool PercentSlider(const char* label, float* factor, float maxPercent = 300.0f) {
    float pct = *factor * 100.0f;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    const bool changed = ImGui::SliderFloat(label, &pct, 0.0f, maxPercent, "%.0f%%");
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        pct = 100.0f; // double-click resets to 100%
        *factor = 1.0f;
        return true;
    }
    if (changed) *factor = pct / 100.0f;
    return changed;
}

void DrawPresetBar(LootPageState& s) {
    const Palette& p = palette();
    const dnd::LootConfig* match = matchingPreset(s);
    const std::string current = match ? match->name : s.config.name + " (modified)";

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, ICON_FA_SLIDERS "  Preset");
    ui::FlowSameLine(ImGui::GetFontSize() * 14);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo("##preset", current.c_str())) {
        ImGui::TextColored(p.textMuted, "Built-in");
        for (const auto& preset : dnd::builtInLootPresets())
            if (ui::Selectable(preset.name.c_str(), match && match->name == preset.name)) s.config.applyPreset(preset);
        if (!s.userPresets.empty()) {
            ImGui::Separator();
            ImGui::TextColored(p.textMuted, "Yours");
            for (const auto& preset : s.userPresets)
                if (ui::Selectable((preset.name + "##user").c_str(), match && match->name == preset.name))
                    s.config.applyPreset(preset);
        }
        ImGui::EndCombo();
    }
    ui::FlowSameLine(ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_FLOPPY_DISK, "Save as a preset")) {
        s.presetName = match && !isBuiltIn(match->name) ? match->name : "";
        ImGui::OpenPopup("save_preset");
    }
    ui::FlowSameLine(ImGui::GetFrameHeight());
    const bool canDelete = match && !isBuiltIn(match->name);
    ImGui::BeginDisabled(!canDelete);
    if (ui::IconButton(ICON_FA_TRASH, "Delete this preset") && canDelete) {
        const std::string name = match->name;
        ui::RequestConfirm(
            "Delete preset \"" + name + "\"?", "Your current settings stay as they are.", "Delete", [&s, name] {
                s.userPresets.erase(std::remove_if(s.userPresets.begin(), s.userPresets.end(),
                                                   [&](const dnd::LootConfig& p) { return p.name == name; }),
                                    s.userPresets.end());
                persist(s);
                Toast("Deleted preset \"" + name + "\"", ToastKind::Info);
            });
    }
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_ROTATE_LEFT "  Reset to DMG defaults"));
    if (ui::Button(ICON_FA_ROTATE_LEFT "  Reset to DMG defaults")) {
        const dnd::LootConfig before = s.config;
        s.config.applyPreset(dnd::LootConfig{});
        Toast("Loot settings reset to the DMG defaults", ToastKind::Info, [&s, before] { s.config = before; });
    }

    if (ImGui::BeginPopup("save_preset")) {
        ImGui::TextUnformatted("Save current settings as");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        const bool enter = ImGui::InputTextWithHint("##name", "e.g. Low-magic campaign", &s.presetName,
                                                    ImGuiInputTextFlags_EnterReturnsTrue);
        const std::string name = dnd::trim(s.presetName);
        const bool builtIn = isBuiltIn(name);
        if (builtIn) ImGui::TextColored(p.warning, "That's a built-in preset name.");
        const bool exists = std::any_of(s.userPresets.begin(), s.userPresets.end(),
                                        [&](const dnd::LootConfig& c) { return c.name == name; });
        if (exists) ImGui::TextColored(p.textMuted, "Overwrites your preset \"%s\".", name.c_str());
        ImGui::BeginDisabled(name.empty() || builtIn);
        if (ui::PrimaryButton("Save") || (enter && !name.empty() && !builtIn)) {
            s.config.name = name;
            auto it = std::find_if(s.userPresets.begin(), s.userPresets.end(),
                                   [&](const dnd::LootConfig& c) { return c.name == name; });
            if (it != s.userPresets.end())
                *it = s.config;
            else
                s.userPresets.push_back(s.config);
            persist(s);
            Toast("Saved preset \"" + name + "\"", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
}

void DrawBudgetTableEditor(LootPageState& s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 30, vp->WorkSize.y * 0.75f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Treasure budget by level", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;
    ImGui::PushStyleColor(ImGuiCol_Text, palette().textMuted);
    ImGui::TextWrapped("Gold-piece value of treasure for a party of 4 (scaled by party size). Defaults are derived "
                       "from the 2014 DMG hoard tables and Xanathar's treasure-per-tier guidance.");
    ImGui::PopStyleColor();
    const float footer = ImGui::GetFrameHeightWithSpacing() + 8.0f;
    if (ImGui::BeginTable("##budget", 4,
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH,
                          ImVec2(0, -footer))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.5f);
        for (const char* name : dnd::kBudgetScopeNames) ImGui::TableSetupColumn(name);
        ImGui::TableHeadersRow();
        for (int level = 0; level < 20; ++level) {
            ImGui::TableNextRow();
            ImGui::PushID(level);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%d", level + 1);
            for (int k = 0; k < 3; ++k) {
                ImGui::TableNextColumn();
                ImGui::PushID(k);
                ImGui::SetNextItemWidth(-FLT_MIN);
                int& v = s.config.budgetTable[static_cast<std::size_t>(level)][static_cast<std::size_t>(k)];
                ui::InputInt("##v", &v, 0);
                v = std::max(0, v);
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ui::Button(ICON_FA_ROTATE_LEFT "  Restore defaults")) s.config.budgetTable = dnd::defaultBudgetTable();
    ImGui::SameLine();
    if (ui::PrimaryButton("Done")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Coloured bar showing how the budget is split.
void ShareBar(float gold, float objects, float magic) {
    const Palette& p = palette();
    const float sum = std::max(0.0001f, gold + objects + magic);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = ImGui::GetFontSize() * 0.6f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec4 colors[] = {coinColor("gp"), p.info, ui::RarityColor("very rare")};
    const float shares[] = {gold, objects, magic};
    float x = pos.x;
    for (int i = 0; i < 3; ++i) {
        const float w = width * shares[i] / sum;
        if (w > 0) dl->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + w, pos.y + height), ImGui::GetColorU32(colors[i]));
        x += w;
    }
    ImGui::Dummy(ImVec2(width, height));
}

void DrawDmgControls(LootPageState& s) {
    dnd::LootConfig& c = s.config;
    ui::SectionLabel("Treasure type");
    int kind = c.hoard ? 1 : 0;
    const char* kinds[] = {ICON_FA_SKULL "  Individual", ICON_FA_GEM "  Treasure hoard"};
    if (ui::SegmentedControl("kind", kinds, 2, &kind)) c.hoard = kind == 1;
    ImGui::SameLine();
    ui::HelpMarker("Individual treasure is what a single monster carries. A hoard is a dragon's or a dungeon boss's "
                   "stash: coins, gems, art objects and magic items.");
    ui::SectionLabel("Challenge rating");
    const char* tiers[std::size(dnd::kCrTiers)];
    for (std::size_t i = 0; i < std::size(dnd::kCrTiers); ++i) tiers[i] = dnd::kCrTiers[i].label;
    ui::SegmentedControl("tier", tiers, static_cast<int>(std::size(dnd::kCrTiers)), &c.crTier);

    ui::SectionLabel("Rules edition");
    const char* editions[] = {"2014 (DMG)", "2024 (XDMG)", "Both, mixed"};
    if (ui::SegmentedControl("edition", editions, 3, &c.edition)) c.sources = dnd::editionSources(c.edition);
    ImGui::SameLine();
    ui::HelpMarker("Which Dungeon Master's Guide tables to roll on. \"Both\" picks one of them for each roll; every "
                   "item shows which edition it comes from.");
    if (c.edition != 0) {
        ImGui::SameLine(0, 24);
        const char* themes[] = {"Random theme", "Arcana", "Armaments", "Implements", "Relics"};
        int theme = 0;
        for (int i = 0; i < 4; ++i)
            if (c.theme == dnd::kItemThemes[i]) theme = i + 1;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
        if (ImGui::Combo("##theme", &theme, themes, 5)) c.theme = theme == 0 ? "" : dnd::kItemThemes[theme - 1];
        ui::Tooltip("2024 magic items come from a theme: arcana (wizardly), armaments (weapons and armor), "
                    "implements (tools and wands) or relics (holy and ancient)");
    }

    ImGui::Spacing();
    ui::SectionLabel("Adjust the official amounts");
    PercentSlider("Gold", &c.coinMultiplier);
    ui::Tooltip("Scales every coin amount. Double-click to reset to 100%.");
    ui::FlowSameLine(SliderRowWidth("Objects"), Px(24));
    PercentSlider("Objects", &c.objectMultiplier);
    ui::Tooltip("Scales how many gems and art objects appear.");
    ui::FlowSameLine(SliderRowWidth("Magic items"), Px(24));
    PercentSlider("Magic items", &c.magicMultiplier);
    ui::Tooltip("Scales how many magic items appear (fractions round up or down at random).");
}

void DrawBudgetControls(LootPageState& s) {
    dnd::LootConfig& c = s.config;
    const Palette& p = palette();
    ui::SectionLabel("Budget for");
    int scope = static_cast<int>(c.scope);
    const char* scopes[] = {ICON_FA_KHANDA "  One encounter", ICON_FA_GEM "  One hoard",
                            ICON_FA_CHART_LINE "  A whole level"};
    if (ui::SegmentedControl("scope", scopes, 3, &scope)) c.scope = static_cast<dnd::BudgetScope>(scope);

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    ImGui::SliderInt("Party level", &c.partyLevel, 1, 20);
    ImGui::SameLine(0, 24);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::SliderInt("Party size", &c.partySize, 1, 8);
    ImGui::SameLine(0, 24);
    float spread = c.variance * 100.0f;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    if (ImGui::SliderFloat("Variance", &spread, 0.0f, 50.0f, "+/- %.0f%%")) c.variance = spread / 100.0f;
    ui::Tooltip("How much each roll may differ from the budget");

    const int budget = dnd::baseBudget(c);
    ImGui::TextColored(p.textMuted, "Budget:");
    ImGui::SameLine();
    {
        ScopedFont font(fonts().heading, 1.25f);
        ImGui::TextColored(coinColor("gp"), "%s gp", withThousands(budget).c_str());
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_TABLE "  Edit budget table")) ImGui::OpenPopup("Treasure budget by level");
    DrawBudgetTableEditor(s);

    ImGui::Spacing();
    ui::SectionLabel("Split the budget");
    const float sum = std::max(0.0001f, c.goldShare + c.objectShare + c.magicShare);
    auto share = [&](const char* label, float* value) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
        char format[48];
        std::snprintf(format, sizeof(format), "%%.0f  (%.0f%%%%)", *value / sum * 100.0f);
        ImGui::SliderFloat(label, value, 0.0f, 100.0f, format);
    };
    // Each slider with its label; they wrap to a new line when the row is full (any zoom, #406).
    share("Gold", &c.goldShare);
    ui::FlowSameLine(SliderRowWidth("Objects"), Px(24));
    share("Objects", &c.objectShare);
    ui::FlowSameLine(SliderRowWidth("Magic items"), Px(24));
    share("Magic items", &c.magicShare);
    ui::Tooltip("Weights, not percentages: the bracket shows each share of the total");
    ShareBar(c.goldShare, c.objectShare, c.magicShare);
}

void DrawControls(ToolContext& ctx, LootPageState& s) {
    ui::SectionLabel("Mode");
    int mode = static_cast<int>(s.config.mode);
    const char* modes[] = {ICON_FA_BOOK "  DMG tables", ICON_FA_SCALE_BALANCED "  Budget split"};
    if (ui::SegmentedControl("mode", modes, 2, &mode)) s.config.mode = static_cast<dnd::LootMode>(mode);
    ImGui::SameLine();
    ui::HelpMarker("DMG tables: roll the official treasure tables, then scale gold, objects and magic items.\n"
                   "Budget split: pick a gp value from party level and size, then divide it between gold, "
                   "objects (gems & art) and magic items.");
    ImGui::Spacing();
    if (s.config.mode == dnd::LootMode::DmgTables)
        DrawDmgControls(s);
    else
        DrawBudgetControls(s);

    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_DICE "  Generate loot", ImVec2(ImGui::GetFontSize() * 12, 0))) generate(ctx, s);
    if (s.result) {
        ImGui::SameLine();
        if (ui::Button(ICON_FA_XMARK "  Clear")) {
            s.result.reset();
            s.card.reset();
        }
    }
    if (ctx.data.attempted && !ctx.data.hasLoot()) {
        ImGui::SameLine();
        ImGui::TextColored(palette().warning, ICON_FA_TRIANGLE_EXCLAMATION "  No 5etools data: limited results.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Set up")) ctx.navigate("settings");
    }
}

// ---- Magic item weighting ------------------------------------------------------------------------

// Lays sliders out in a 3-column table so labels line up.
template <typename DrawCell>
void SliderGrid(const char* id, int count, DrawCell drawCell) {
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingStretchSame)) return;
    for (int i = 0; i < count; ++i) {
        ImGui::TableNextColumn();
        ImGui::PushID(i);
        drawCell(i);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void DrawRarityWeights(LootPageState& s) {
    ui::SectionLabel("Rarity");
    ImGui::SameLine();
    ui::HelpMarker(s.config.mode == dnd::LootMode::DmgTables
                       ? "DMG tables: scales how many items of each rarity appear (0% removes them)."
                       : "Budget split: how likely each rarity is when buying items (0% never).");
    SliderGrid("##rarity", dnd::kRarityCount, [&](int r) {
        ImGui::PushStyleColor(ImGuiCol_Text, ui::RarityColor(dnd::kRarityKeys[static_cast<std::size_t>(r)]));
        std::string label = dnd::kRarityKeys[static_cast<std::size_t>(r)];
        label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
        PercentSlider(label.c_str(), &s.config.rarityWeights[static_cast<std::size_t>(r)]);
        ImGui::PopStyleColor();
    });
}

void DrawCategoryWeights(LootPageState& s) {
    if (!ImGui::TreeNode(ICON_FA_LAYER_GROUP "  Item categories")) return;
    SliderGrid("##categories", dnd::kCategoryCount, [&](int i) {
        PercentSlider(dnd::kCategoryNames[static_cast<std::size_t>(i)],
                      &s.config.categoryWeights[static_cast<std::size_t>(i)]);
    });
    if (ImGui::SmallButton("All 100%")) s.config.categoryWeights.fill(1.0f);
    ImGui::TreePop();
}

void DrawSources(LootPageState& s, FiveToolsStore& store) {
    if (!ImGui::TreeNode(ICON_FA_BOOK_OPEN "  Source books")) return;
    // Sources that have magic items, most items first.
    static std::vector<std::pair<std::string, int>> sources;
    static int builtFor = -1;
    if (builtFor != store.generation) {
        std::map<std::string, int> counts;
        if (store.hasItems())
            for (const auto& item : store.data.items->items)
                if (dnd::isMagicItem(item)) ++counts[item.source];
        sources.assign(counts.begin(), counts.end());
        std::sort(sources.begin(), sources.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        builtFor = store.generation;
    }
    if (sources.empty()) {
        ImGui::TextColored(palette().textMuted, "Load the 5etools data to choose source books.");
        ImGui::TreePop();
        return;
    }
    auto& selected = s.config.sources;
    bool all = selected.empty();
    if (ImGui::Checkbox("Every book", &all))
        selected = all ? std::vector<std::string>{} : dnd::editionSources(s.config.edition);
    ImGui::SameLine();
    ui::HelpMarker("By default the books of the chosen edition: DMG (2014) and/or XDMG (2024).");
    ImGui::SameLine(0, 24);
    std::string summary;
    for (const auto& src : selected) summary += (summary.empty() ? "" : ", ") + src;
    ImGui::BeginDisabled(all);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    static std::string filter;
    if (ImGui::BeginCombo("##sources", all ? "Every book" : summary.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ImGui::IsWindowAppearing()) {
            filter.clear();
            ImGui::SetKeyboardFocusHere();
        }
        ui::SearchBox("##source_filter", filter, "Filter books");
        for (const auto& [source, count] : sources) {
            if (!dnd::containsIgnoreCase(source, filter)) continue;
            bool on = std::find(selected.begin(), selected.end(), source) != selected.end();
            const std::string brew = dnd::homebrewTitle(source);
            const std::string label =
                source + "  (" + std::to_string(count) + " items" + (brew.empty() ? ")" : ", homebrew: " + brew + ")");
            if (ImGui::Checkbox(label.c_str(), &on)) {
                if (on)
                    selected.push_back(source);
                else
                    selected.erase(std::remove(selected.begin(), selected.end(), source), selected.end());
                if (selected.empty()) selected = dnd::editionSources(s.config.edition);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::TreePop();
}

void DrawBlockPin(LootPageState& s, FiveToolsStore& store) {
    const Palette& p = palette();
    if (!ImGui::TreeNode(ICON_FA_THUMBTACK "  Block or pin specific items")) return;
    auto& blocked = s.config.blocked;
    auto& pinned = s.config.pinned;

    ui::SearchBox("##item_search", s.itemSearch, "Find a magic item", ImGui::GetFontSize() * 18);
    if (s.itemSearch.size() >= 2 && store.hasItems()) {
        std::vector<std::pair<int, const dnd::Item*>> matches;
        std::set<std::string> seen;
        for (const auto& item : store.data.items->items) {
            if (!dnd::isMagicItem(item) || seen.count(item.name)) continue;
            const int score = dnd::fuzzyScore(item.name, s.itemSearch);
            if (score > 0 && dnd::containsIgnoreCase(item.name, s.itemSearch.substr(0, 1))) {
                matches.emplace_back(score, &item);
                seen.insert(item.name);
            }
        }
        std::stable_sort(matches.begin(), matches.end(),
                         [](const auto& a, const auto& b) { return a.first > b.first; });
        if (matches.size() > 8) matches.resize(8);
        for (const auto& [score, item] : matches) {
            ImGui::PushID(item);
            const bool isBlocked = std::find(blocked.begin(), blocked.end(), item->name) != blocked.end();
            const bool isPinned = std::find(pinned.begin(), pinned.end(), item->name) != pinned.end();
            ImGui::BeginDisabled(isPinned);
            if (ImGui::SmallButton(ICON_FA_THUMBTACK " Pin")) {
                pinned.push_back(item->name);
                blocked.erase(std::remove(blocked.begin(), blocked.end(), item->name), blocked.end());
            }
            ImGui::EndDisabled();
            ui::Tooltip("Pinned items are 5x as likely to be picked");
            ImGui::SameLine();
            ImGui::BeginDisabled(isBlocked);
            if (ImGui::SmallButton(ICON_FA_BAN " Block")) {
                blocked.push_back(item->name);
                pinned.erase(std::remove(pinned.begin(), pinned.end(), item->name), pinned.end());
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextColored(ui::RarityColor(item->rarity), "%s", item->name.c_str());
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%s", item->rarity.c_str());
            ImGui::PopID();
        }
    }

    auto chips = [&](const char* label, std::vector<std::string>& list, const ImVec4& color) {
        if (list.empty()) return;
        ui::SectionLabel(label);
        std::string remove;
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (i > 0) {
                ImGui::SameLine();
                if (ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(list[i].c_str()).x + ImGui::GetFontSize() * 2 >
                    right)
                    ImGui::NewLine();
            }
            bool closed = false;
            ui::Chip(list[i].c_str(), color, true, &closed);
            if (closed) remove = list[i];
        }
        if (!remove.empty()) list.erase(std::remove(list.begin(), list.end(), remove), list.end());
    };
    chips("Pinned", pinned, p.accent);
    chips("Blocked", blocked, p.danger);
    if (pinned.empty() && blocked.empty()) ImGui::TextColored(p.textMuted, "Nothing blocked or pinned.");
    ImGui::TreePop();
}

void DrawPrices(LootPageState& s) {
    if (!ImGui::TreeNode(ICON_FA_TAGS "  Item prices (budget mode)")) return;
    ImGui::TextColored(palette().textMuted, "Price range per rarity, used to spend the magic item share.");
    if (ImGui::BeginTable("##prices", 2, ImGuiTableFlags_SizingFixedFit)) {
        for (int r = 0; r < dnd::kRarityCount; ++r) {
            ImGui::TableNextRow();
            ImGui::PushID(r);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ui::RarityColor(dnd::kRarityKeys[static_cast<std::size_t>(r)]), "%s",
                               dnd::kRarityKeys[static_cast<std::size_t>(r)]);
            auto& price = s.config.prices[static_cast<std::size_t>(r)];
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ui::InputInt("##min", &price.min, 0);
            ImGui::SameLine();
            ImGui::TextUnformatted("to");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ui::InputInt("gp##max", &price.max, 0);
            price.min = std::max(1, price.min);
            price.max = std::max(price.min, price.max);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT "  Xanathar's defaults")) s.config.prices = dnd::defaultRarityPrices();
    ImGui::TreePop();
}

void DrawMagicSettings(LootPageState& s, FiveToolsStore& store) {
    DrawRarityWeights(s);
    ImGui::Spacing();
    DrawCategoryWeights(s);
    DrawSources(s, store);
    DrawBlockPin(s, store);
    DrawPrices(s);
    if (!dnd::usesOfficialItemTables(s.config) && s.config.mode == dnd::LootMode::DmgTables)
        ImGui::TextColored(palette().textMuted,
                           ICON_FA_CIRCLE_INFO "  Items are drawn from items.json with these weights "
                                               "instead of the official tables A-I.");
}

} // namespace MyApp::loot
