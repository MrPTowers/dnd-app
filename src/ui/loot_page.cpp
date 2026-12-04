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

namespace MyApp {

namespace {

// ---- State ---------------------------------------------------------------------------------

struct LootPageState {
    bool initialized = false;
    dnd::LootConfig config;
    dnd::LootConfig savedConfig; // what's on disk, to detect changes
    std::vector<dnd::LootConfig> userPresets;
    std::string presetName; // "save as" input
    std::string itemSearch; // block/pin search
    std::optional<dnd::LootResult> result;
    dnd::LootConfig resultConfig; // config the result was generated with
    int resultBudget = 0;
    std::optional<dnd::LootItem> card; // item shown in the item card window
    // Split coins: who shares, and who gets the remainder.
    std::vector<std::string> splitNames;
    std::vector<char> splitPick;
    int splitExtra = 0;
    bool splitDone = false; // this result's coins were given out
};

std::string presetsPath() { return dnd::userFile("loot_presets.json"); }

void persist(LootPageState& s) {
    if (dnd::saveLootPresets(presetsPath(), {s.config, s.userPresets})) s.savedConfig = s.config;
}

LootPageState& state() {
    static LootPageState s;
    if (!s.initialized) {
        s.initialized = true;
        if (auto file = dnd::loadLootPresets(presetsPath())) {
            s.config = file->last;
            s.userPresets = file->presets;
        }
        s.savedConfig = s.config;
    }
    return s;
}

// Finds a preset (built-in first) whose settings match the current config.
const dnd::LootConfig* matchingPreset(const LootPageState& s) {
    static const std::vector<dnd::LootConfig> builtIns = dnd::builtInLootPresets();
    auto matches = [&](const dnd::LootConfig& p) {
        dnd::LootConfig candidate = s.config;
        candidate.applyPreset(p);
        return candidate == s.config;
    };
    for (const auto& p : builtIns)
        if (matches(p)) return &p;
    for (const auto& p : s.userPresets)
        if (matches(p)) return &p;
    return nullptr;
}

bool isBuiltIn(const std::string& name) {
    for (const auto& p : dnd::builtInLootPresets())
        if (p.name == name) return true;
    return false;
}

// ---- Formatting -----------------------------------------------------------------------------

std::string withThousands(int value) {
    std::string digits = std::to_string(value < 0 ? -value : value), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return value < 0 ? "-" + out : out;
}

ImVec4 coinColor(const std::string& coin) {
    if (coin == "pp") return ImVec4(0.78f, 0.84f, 0.90f, 1.0f);
    if (coin == "gp") return ImVec4(0.93f, 0.76f, 0.30f, 1.0f);
    if (coin == "ep") return ImVec4(0.75f, 0.80f, 0.62f, 1.0f);
    if (coin == "sp") return ImVec4(0.72f, 0.74f, 0.78f, 1.0f);
    return ImVec4(0.80f, 0.50f, 0.30f, 1.0f); // cp
}

const char* coinName(const std::string& coin) {
    if (coin == "pp") return "platinum";
    if (coin == "gp") return "gold";
    if (coin == "ep") return "electrum";
    if (coin == "sp") return "silver";
    return "copper";
}

const char* itemTypeName(const dnd::Item& item) {
    static const std::map<std::string, const char*> names = {{"P", "Potion"},
                                                             {"RG", "Ring"},
                                                             {"WD", "Wand"},
                                                             {"RD", "Rod"},
                                                             {"SC", "Scroll"},
                                                             {"ST", "Staff"},
                                                             {"M", "Melee weapon"},
                                                             {"R", "Ranged weapon"},
                                                             {"A", "Ammunition"},
                                                             {"AF", "Ammunition"},
                                                             {"LA", "Light armor"},
                                                             {"MA", "Medium armor"},
                                                             {"HA", "Heavy armor"},
                                                             {"S", "Shield"},
                                                             {"G", "Adventuring gear"},
                                                             {"SCF", "Spellcasting focus"},
                                                             {"INS", "Instrument"},
                                                             {"OTH", "Other"}};
    if (item.staff) return "Staff";
    const auto it = names.find(item.type);
    return it == names.end() ? "Wondrous item" : it->second;
}

int magicValue(const dnd::LootResult& r) {
    int total = 0;
    for (const auto& m : r.magicItems) total += m.valueGp;
    return total;
}

std::string resultAsText(const dnd::LootResult& r) {
    std::string text;
    for (const char* coin : dnd::kCoinOrder) {
        const auto it = r.coins.find(coin);
        if (it != r.coins.end() && it->second > 0) text += withThousands(it->second) + " " + coin + "\n";
    }
    for (const auto* groups : {&r.gems, &r.artObjects})
        for (const auto& g : *groups)
            for (const auto& e : g.entries) text += e + " (" + std::to_string(g.gpEach) + " gp)\n";
    for (const auto& item : r.magicItems) {
        text += item.name + (item.rarity.empty() ? "" : " [" + item.rarity + "]");
        if (item.valueGp > 0) text += " ~" + withThousands(item.valueGp) + " gp";
        text += "\n";
    }
    text += "Coins and objects: " + withThousands(r.totalValueGp()) + " gp\n";
    return text;
}

// ---- Generation -------------------------------------------------------------------------------

void generate(ToolContext& ctx, LootPageState& s) {
    FiveToolsStore& store = ctx.data;
    store.ensureReady();
    const dnd::LootConfig& c = s.config;
    s.result = dnd::generateCustomLoot(store.hasLoot() ? &*store.data.loot : nullptr,
                                       store.hasItems() ? &*store.data.items : nullptr, c, ctx.rng);
    s.resultConfig = c;
    s.splitDone = false;
    s.resultBudget = dnd::baseBudget(c);

    const int total = s.result->totalValueGp() + magicValue(*s.result);
    std::string summary = c.mode == dnd::LootMode::Budget
                              ? std::string(dnd::kBudgetScopeNames[static_cast<std::size_t>(c.scope)]) +
                                    " budget, level " + std::to_string(c.partyLevel) + ": "
                              : std::string(c.hoard ? "Hoard " : "Individual ") +
                                    dnd::kCrTiers[static_cast<std::size_t>(c.crTier)].label + ": ";
    summary += withThousands(total) + " gp";
    if (!s.result->magicItems.empty())
        summary += " incl. " + std::to_string(s.result->magicItems.size()) + " magic items";
    PushHistory("loot", ICON_FA_COINS, "Loot", summary);
}

// ---- Controls ---------------------------------------------------------------------------------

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
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo("##preset", current.c_str())) {
        ImGui::TextColored(p.textMuted, "Built-in");
        for (const auto& preset : dnd::builtInLootPresets())
            if (ImGui::Selectable(preset.name.c_str(), match && match->name == preset.name))
                s.config.applyPreset(preset);
        if (!s.userPresets.empty()) {
            ImGui::Separator();
            ImGui::TextColored(p.textMuted, "Yours");
            for (const auto& preset : s.userPresets)
                if (ImGui::Selectable((preset.name + "##user").c_str(), match && match->name == preset.name))
                    s.config.applyPreset(preset);
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_FLOPPY_DISK, "Save as a preset")) {
        s.presetName = match && !isBuiltIn(match->name) ? match->name : "";
        ImGui::OpenPopup("save_preset");
    }
    ImGui::SameLine();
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
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_ROTATE_LEFT "  Reset to DMG defaults")) {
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
                ImGui::InputInt("##v", &v, 0);
                v = std::max(0, v);
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button(ICON_FA_ROTATE_LEFT "  Restore defaults")) s.config.budgetTable = dnd::defaultBudgetTable();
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
    ImGui::SameLine(0, 24);
    PercentSlider("Objects", &c.objectMultiplier);
    ui::Tooltip("Scales how many gems and art objects appear.");
    ImGui::SameLine(0, 24);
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
    share("Gold", &c.goldShare);
    ImGui::SameLine(0, 24);
    share("Objects", &c.objectShare);
    ImGui::SameLine(0, 24);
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
        if (ImGui::Button(ICON_FA_XMARK "  Clear")) {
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
            ImGui::InputInt("##min", &price.min, 0);
            ImGui::SameLine();
            ImGui::TextUnformatted("to");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ImGui::InputInt("gp##max", &price.max, 0);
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

// ---- Result ------------------------------------------------------------------------------------

// The Split coins popup: an even share to each picked character, the remainder to one of them.
void DrawSplitCoins(LootPageState& s, const dnd::LootResult& r) {
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 24, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Split coins", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const Palette& p = palette();
    static const char* kKeys[] = {"cp", "sp", "ep", "gp", "pp"}; // Character::coins order
    std::array<int, 5> coins{};
    for (std::size_t k = 0; k < 5; ++k)
        if (const auto it = r.coins.find(kKeys[k]); it != r.coins.end()) coins[k] = it->second;
    if (s.splitNames.empty()) {
        ImGui::TextColored(p.textMuted, "This campaign has no characters yet.");
    } else {
        ImGui::TextColored(p.textMuted, "Share between:");
        for (std::size_t i = 0; i < s.splitNames.size(); ++i) {
            bool on = s.splitPick[i] != 0;
            if (ImGui::Checkbox(s.splitNames[i].c_str(), &on)) s.splitPick[i] = on ? 1 : 0;
        }
    }
    std::vector<std::string> picked;
    for (std::size_t i = 0; i < s.splitNames.size(); ++i)
        if (s.splitPick[i]) picked.push_back(s.splitNames[i]);
    const dnd::CoinSplit split = dnd::splitCoins(coins, static_cast<int>(picked.size()));
    const auto describe = [](const std::array<int, 5>& v) {
        std::string text;
        for (int k = 4; k >= 0; --k)
            if (v[static_cast<std::size_t>(k)] > 0)
                text += (text.empty() ? "" : ", ") + withThousands(v[static_cast<std::size_t>(k)]) + " " + kKeys[k];
        return text.empty() ? std::string("nothing") : text;
    };
    const bool anyRemainder = std::any_of(split.remainder.begin(), split.remainder.end(), [](int v) { return v > 0; });
    ImGui::Spacing();
    if (!picked.empty()) {
        ImGui::Text("Each gets %s", describe(split.share).c_str());
        if (anyRemainder) {
            s.splitExtra = std::clamp(s.splitExtra, 0, static_cast<int>(picked.size()) - 1);
            ImGui::Text("Left over: %s, to", describe(split.remainder).c_str());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
            if (ImGui::BeginCombo("##extra", picked[static_cast<std::size_t>(s.splitExtra)].c_str())) {
                for (std::size_t i = 0; i < picked.size(); ++i)
                    if (ImGui::Selectable(picked[i].c_str(), static_cast<int>(i) == s.splitExtra))
                        s.splitExtra = static_cast<int>(i);
                ImGui::EndCombo();
            }
        }
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(picked.empty());
    if (ImGui::Button(ICON_FA_COINS "  Give")) {
        const std::string extraTo = anyRemainder ? picked[static_cast<std::size_t>(s.splitExtra)] : "";
        const int saved = GiveCoinsToCharacters(picked, split.share, extraTo, split.remainder);
        if (saved > 0) {
            s.splitDone = true;
            Toast("Coins added to " + std::to_string(saved) + (saved == 1 ? " character" : " characters"),
                  ToastKind::Success);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void DrawCoins(const dnd::LootResult& r) {
    const Palette& p = palette();
    ui::SectionLabel("Coins");
    bool any = false;
    const ImVec2 tile(ImGui::GetFontSize() * 7.5f, ImGui::GetFontSize() * 3.6f);
    for (const char* coin : dnd::kCoinOrder) {
        const auto it = r.coins.find(coin);
        if (it == r.coins.end() || it->second == 0) continue;
        if (any) ImGui::SameLine();
        any = true;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::Dummy(tile);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec4 color = coinColor(coin);
        dl->AddRectFilled(pos, ImVec2(pos.x + tile.x, pos.y + tile.y),
                          ImGui::GetColorU32(ui::Mix(p.surfaceRaised, p.border, 0.25f)), 8.0f);
        const float r0 = ImGui::GetFontSize() * 0.75f;
        const ImVec2 center(pos.x + r0 + 10.0f, pos.y + tile.y * 0.5f);
        dl->AddCircleFilled(center, r0, ImGui::GetColorU32(color));
        dl->AddCircle(center, r0 * 0.72f, ImGui::GetColorU32(ui::Mix(color, ImVec4(0, 0, 0, 1), 0.3f)), 0, 1.5f);
        ImGui::PushFont(fonts().heading, ImGui::GetStyle().FontSizeBase * 1.3f);
        const std::string amount = withThousands(it->second);
        dl->AddText(ImVec2(center.x + r0 + 8.0f, pos.y + 6.0f), ImGui::GetColorU32(p.text), amount.c_str());
        ImGui::PopFont();
        dl->AddText(ImVec2(center.x + r0 + 8.0f, pos.y + tile.y - ImGui::GetFontSize() - 6.0f),
                    ImGui::GetColorU32(p.textMuted), coinName(coin));
    }
    if (!any) ImGui::TextColored(p.textMuted, "No coins");
}

void DrawTreasureGroups(const char* title, const char* icon, const std::vector<dnd::TreasureGroup>& groups) {
    if (groups.empty()) return;
    ImGui::Spacing();
    ui::SectionLabel(title);
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const auto& g = groups[i];
        const std::string header =
            std::string(icon) + "  " + std::to_string(g.entries.size()) + " x " + withThousands(g.gpEach) + " gp  (" +
            withThousands(g.gpEach * static_cast<int>(g.entries.size())) + " gp)##" + title + std::to_string(i);
        if (ImGui::TreeNodeEx(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
            // Group identical entries, keeping first-seen order: "Amber (...)  x3".
            std::vector<std::pair<std::string, int>> counted;
            for (const auto& e : g.entries) {
                auto it = std::find_if(counted.begin(), counted.end(), [&](const auto& c) { return c.first == e; });
                if (it == counted.end())
                    counted.emplace_back(e, 1);
                else
                    ++it->second;
            }
            for (const auto& [entry, count] : counted) {
                if (count > 1)
                    ImGui::BulletText("%s  x%d", entry.c_str(), count);
                else
                    ImGui::BulletText("%s", entry.c_str());
            }
            ImGui::TreePop();
        }
    }
}

// What we know about a loot item: its items.json entry, or the magic variant it came from.
struct ItemDetails {
    std::string type, rarity, attunement, source;
    int valueGp = 0;
    std::vector<std::string> entries;
    std::string base; // for variants
};

ItemDetails detailsFor(ToolContext& ctx, const dnd::LootItem& item) {
    ItemDetails d;
    d.rarity = item.rarity;
    d.source = item.source;
    if (!ctx.data.hasItems()) return d;
    const dnd::ItemData& items = *ctx.data.data.items;
    if (const dnd::Item* known = items.find(item.name, item.source.empty() ? "DMG" : item.source)) {
        d.type = itemTypeName(*known);
        if (!known->rarity.empty()) d.rarity = known->rarity;
        d.attunement = known->attunement;
        d.source = known->source;
        d.valueGp = known->valueCp / 100;
        d.entries = known->entries;
    } else if (!item.variant.empty()) {
        if (const dnd::MagicVariant* v = dnd::findVariant(items, item.variant, item.source)) {
            d.type = "Magic " + std::string(item.variant.find("Armor") != std::string::npos ? "armor" : "weapon") +
                     " (" + item.variant + ")";
            d.attunement = v->attunement;
            d.entries = v->entries;
            d.base = item.base;
        }
    }
    return d;
}

std::string attunementText(const std::string& a) {
    if (a.empty()) return "";
    return a == "yes" ? "requires attunement" : "requires attunement " + a;
}

// Saves an item note (for handouts) into the vault layout's items folder.
void SaveItemNote(ToolContext& ctx, const dnd::LootItem& item) {
    if (!vaultStore().ready()) return;
    const ItemDetails d = detailsFor(ctx, item);
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string folder = LayoutFolder("item");
    const std::string rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(item.name) + ".md";
    if (dnd::fileStamp(vault.absolutePath(rel)).exists) {
        Toast("A note called " + rel + " already exists", ToastKind::Warning);
        return;
    }
    dnd::Note note = dnd::Note::parse("");
    note.setList("tags", {"item", "dnd-toolbox/item"});
    if (!d.rarity.empty()) note.set("rarity", d.rarity);
    if (!d.type.empty()) note.set("type", d.type);
    if (!d.attunement.empty()) note.set("attunement", d.attunement == "yes" ? "true" : d.attunement);
    if (!d.source.empty()) note.set("source", d.source);
    if (item.edition()) note.set("edition", item.edition());
    if (d.valueGp > 0) note.set("value-gp", d.valueGp);
    std::string body = "# " + item.name + "\n\n";
    std::string meta = d.type;
    if (!d.rarity.empty()) meta += (meta.empty() ? "" : ", ") + d.rarity;
    if (!d.attunement.empty()) meta += " (" + attunementText(d.attunement) + ")";
    if (!meta.empty()) body += "*" + meta + "*\n\n";
    for (const auto& e : d.entries) body += dnd::monsterPlainText(e) + "\n\n";
    note.body = body;
    std::string error;
    if (dnd::writeFileAtomic(vault.absolutePath(rel), note.serialize(), &error)) {
        vaultStore().refreshSoon();
        Toast("Created " + rel, ToastKind::Success);
    } else {
        Toast("Couldn't create the note: " + error, ToastKind::Error);
    }
}

void DrawItemCard(ToolContext& ctx, LootPageState& s) {
    if (!s.card) return;
    const Palette& p = palette();
    const dnd::LootItem& item = *s.card;
    const ItemDetails d = detailsFor(ctx, item);
    bool open = true;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 size(ImGui::GetFontSize() * 26, ImGui::GetFontSize() * 24);
    ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - size.x - 24, vp->WorkPos.y + 80),
                            ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ICON_FA_WAND_SPARKLES "  Item###item_card", &open)) {
        const ImVec4 color = d.rarity.empty() ? p.text : ui::RarityColor(d.rarity);
        {
            ScopedFont font(fonts().heading, 1.3f);
            ImGui::TextColored(color, "%s", item.name.c_str());
        }
        std::string meta = d.type;
        if (!d.rarity.empty()) meta += (meta.empty() ? "" : ", ") + d.rarity;
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.textMuted, "%s%s%s", meta.c_str(), d.attunement.empty() ? "" : " - ",
                           attunementText(d.attunement).c_str());
        ImGui::PopTextWrapPos();
        if (const int edition = item.edition()) {
            ui::Chip((std::to_string(edition) + " " + d.source).c_str(), edition == 2024 ? p.info : p.textMuted);
            ui::HomebrewMark(d.source);
            if (d.valueGp > 0) ImGui::SameLine();
        }
        if (d.valueGp > 0) ImGui::TextColored(p.textMuted, "Value: %s gp", withThousands(d.valueGp).c_str());
        if (!d.base.empty()) ImGui::TextColored(p.textMuted, "Base item: %s", d.base.c_str());
        ImGui::Separator();
        if (d.entries.empty()) ImGui::TextColored(p.textMuted, "No description in the 5etools data.");
        for (const auto& e : d.entries) {
            DrawTaggedText(ctx, e, item.name);
            ImGui::Dummy(ImVec2(0, 3));
        }
        ImGui::Separator();
        ui::CopyButton("copy_item", item.name, "Copy the name");
        if (vaultStore().ready()) {
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  Save item note")) SaveItemNote(ctx, item);
            ui::Tooltip(("Creates a note in " + LayoutFolder("item")).c_str());
        }
    }
    ImGui::End();
    if (!open) s.card.reset();
}

void DrawMagicItems(ToolContext& ctx, LootPageState& s, dnd::LootResult& r) {
    if (r.magicItems.empty()) return;
    const Palette& p = palette();
    ImGui::Spacing();
    ui::SectionLabel("Magic items");
    for (std::size_t i = 0; i < r.magicItems.size(); ++i) {
        auto& item = r.magicItems[i];
        ImGui::PushID(static_cast<int>(i));
        const ImVec4 color = item.rarity.empty() ? p.text : ui::RarityColor(item.rarity);
        ImGui::TextColored(color, ICON_FA_WAND_SPARKLES);
        ImGui::SameLine();
        if (ImGui::Selectable(item.name.c_str(), s.card && s.card->name == item.name, ImGuiSelectableFlags_None,
                              ImVec2(ImGui::CalcTextSize(item.name.c_str()).x, 0)))
            s.card = item;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
            const ItemDetails d = detailsFor(ctx, item);
            ui::BeginContainedTooltip();
            ImGui::TextUnformatted(item.name.c_str());
            std::string meta = d.type;
            if (!d.rarity.empty()) meta += (meta.empty() ? "" : ", ") + d.rarity;
            if (!meta.empty()) ImGui::TextColored(p.textMuted, "%s", meta.c_str());
            if (!d.attunement.empty()) ImGui::TextColored(p.textMuted, "%s", attunementText(d.attunement).c_str());
            if (d.valueGp > 0) ImGui::TextColored(p.textMuted, "Value: %s gp", withThousands(d.valueGp).c_str());
            if (item.edition()) ImGui::TextColored(p.textMuted, "%d rules (%s)", item.edition(), d.source.c_str());
            if (!d.entries.empty()) {
                std::string first = dnd::monsterPlainText(d.entries.front());
                if (first.size() > 220) first = first.substr(0, 217) + "...";
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22);
                ImGui::TextUnformatted(first.c_str());
                ImGui::PopTextWrapPos();
            }
            ImGui::TextColored(p.textMuted, "Click for the full description");
            ImGui::EndTooltip();
        }
        if (!item.rarity.empty()) {
            ImGui::SameLine();
            ui::Chip(item.rarity.c_str(), color);
        }
        if (const int edition = item.edition()) {
            ImGui::SameLine();
            const std::string tag = std::to_string(edition) + " " + item.source;
            ui::Chip(tag.c_str(), edition == 2024 ? p.info : p.textMuted);
            ui::Tooltip(edition == 2024 ? "2024 rules item" : "2014 rules item");
        }
        if (item.valueGp > 0) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "~%s gp", withThousands(item.valueGp).c_str());
        }
        if (!item.note.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "- %s", item.note.c_str());
        }
        if (!item.variant.empty() && ctx.data.hasItems()) {
            ImGui::SameLine();
            if (ui::IconButton(ICON_FA_SHUFFLE, ("Another " + item.variant + " (different base item)").c_str()))
                dnd::rerollVariant(item, *ctx.data.data.items, ctx.rng);
        }
        ImGui::PopID();
    }
}

void DrawReceipt(ToolContext& ctx, LootPageState& s) {
    const Palette& p = palette();
    dnd::LootResult& r = *s.result;
    const dnd::LootConfig& c = s.resultConfig;
    const bool budget = c.mode == dnd::LootMode::Budget;

    ImGui::BeginGroup();
    {
        ScopedFont font(fonts().heading, 1.4f);
        ImGui::TextUnformatted(budget ? "Treasure" : c.hoard ? "Treasure Hoard" : "Individual Treasure");
    }
    if (budget)
        ImGui::TextColored(p.textMuted, "%s budget, level %d, %d players - target %s gp",
                           dnd::kBudgetScopeNames[static_cast<std::size_t>(c.scope)], c.partyLevel, c.partySize,
                           withThousands(s.resultBudget).c_str());
    else
        ImGui::TextColored(p.textMuted, "%s", dnd::kCrTiers[static_cast<std::size_t>(c.crTier)].label);
    ImGui::EndGroup();

    // Total value, right-aligned.
    const int magic = magicValue(r);
    const std::string total = withThousands(r.totalValueGp() + magic) + " gp";
    ImGui::PushFont(fonts().heading, ImGui::GetStyle().FontSizeBase * 2.0f);
    const float tw = ImGui::CalcTextSize(total.c_str()).x;
    ImGui::PopFont();
    ImGui::SameLine(ImGui::GetContentRegionMax().x - tw);
    ImGui::BeginGroup();
    ui::SectionLabel(budget ? "Total value" : "Coins & objects");
    {
        ScopedFont font(fonts().heading, 2.0f);
        ImGui::TextColored(coinColor("gp"), "%s", total.c_str());
    }
    ImGui::EndGroup();

    ImGui::Separator();
    ImGui::Spacing();
    DrawCoins(r);
    DrawTreasureGroups("Gemstones", ICON_FA_GEM, r.gems);
    DrawTreasureGroups("Art objects", ICON_FA_PALETTE, r.artObjects);
    DrawMagicItems(ctx, s, r);
    if (!r.tables.empty()) ImGui::TextColored(p.textMuted, ICON_FA_BOOK "  Rolled on the %s tables", r.tables.c_str());
    for (const auto& w : r.warnings) ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  %s", w.c_str());

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (ImGui::Button(ICON_FA_ROTATE "  Re-roll")) {
        s.config = s.resultConfig;
        generate(ctx, s);
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_COPY "  Copy as text")) {
        ImGui::SetClipboardText(resultAsText(r).c_str());
        Toast("Treasure copied to clipboard", ToastKind::Success);
    }
    if (campaigns().active()) {
        const bool anyCoins =
            std::any_of(r.coins.begin(), r.coins.end(), [](const auto& coin) { return coin.second > 0; });
        if (anyCoins) {
            ImGui::SameLine();
            ImGui::BeginDisabled(s.splitDone);
            if (ImGui::Button(ICON_FA_COINS "  Split coins")) {
                s.splitNames = CampaignCharacterNames();
                s.splitPick.assign(s.splitNames.size(), 1);
                s.splitExtra = 0;
                ImGui::OpenPopup("Split coins");
            }
            ImGui::EndDisabled();
            ui::Tooltip(s.splitDone ? "These coins were already given out"
                                    : "Give each character an even share of the coins");
            DrawSplitCoins(s, r);
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_BOOK_ATLAS "  Add to loot log")) {
            std::vector<std::string> lines;
            const std::string text = resultAsText(r);
            std::size_t start = 0;
            while (start < text.size()) {
                const std::size_t end = text.find('\n', start);
                if (end == std::string::npos) {
                    lines.push_back(text.substr(start));
                    break;
                }
                lines.push_back(text.substr(start, end - start));
                start = end + 1;
            }
            const std::string title = (budget ? std::string("Treasure")
                                              : std::string(c.hoard ? "Hoard " : "Individual ") +
                                                    dnd::kCrTiers[static_cast<std::size_t>(c.crTier)].label) +
                                      " (" + withThousands(r.totalValueGp() + magicValue(r)) + " gp)";
            AddLootToLog(title, lines);
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FEATHER_POINTED "  Add to session note")) {
            std::vector<std::string> bullets;
            const std::string text = resultAsText(r);
            std::size_t start = 0;
            while (start < text.size()) {
                const std::size_t end = text.find('\n', start);
                const std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
                if (!line.empty()) bullets.push_back("- " + line);
                if (end == std::string::npos) break;
                start = end + 1;
            }
            AppendToSession("Loot", bullets);
        }
    }
    if (!budget) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "Magic item values aren't included in the total.");
    }
}

} // namespace

std::string RollLootForEncounter(ToolContext& ctx, int crTier, bool hoard, std::vector<std::string>& lines) {
    FiveToolsStore& store = ctx.data;
    store.ensureReady();
    dnd::LootConfig c = state().config; // the Loot page's settings (multipliers, edition)
    c.mode = dnd::LootMode::DmgTables;
    c.hoard = hoard;
    c.crTier = std::clamp(crTier, 0, static_cast<int>(std::size(dnd::kCrTiers)) - 1);
    const dnd::LootResult r = dnd::generateCustomLoot(store.hasLoot() ? &*store.data.loot : nullptr,
                                                      store.hasItems() ? &*store.data.items : nullptr, c, ctx.rng);
    lines.clear();
    std::istringstream in(resultAsText(r));
    for (std::string line; std::getline(in, line);)
        if (!line.empty()) lines.push_back(line);
    return std::string(hoard ? "Hoard " : "Individual ") + dnd::kCrTiers[static_cast<std::size_t>(c.crTier)].label +
           " (" + withThousands(r.totalValueGp() + magicValue(r)) + " gp)";
}

void QuickGenerateLoot(ToolContext& ctx, bool hoard) {
    LootPageState& s = state();
    s.config.mode = dnd::LootMode::DmgTables;
    s.config.hoard = hoard;
    generate(ctx, s);
}

void DemoLoot(ToolContext& ctx) {
    LootPageState& s = state();
    s.config.hoard = true;
    s.config.crTier = 1;
    for (int i = 0; i < 20; ++i) { // keep rolling until the demo shows some magic items
        generate(ctx, s);
        if (s.result && s.result->magicItems.size() >= 2 && !s.result->gems.empty()) break;
    }
    if (s.result && !s.result->magicItems.empty()) s.card = s.result->magicItems.front();
}

void DrawLootPage(ToolContext& ctx) {
    LootPageState& s = state();
    DrawItemCard(ctx, s);

    ui::BeginCard("presets");
    DrawPresetBar(s);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("controls");
    DrawControls(ctx, s);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("magic", nullptr);
    const bool open =
        ImGui::TreeNodeEx(ICON_FA_WAND_SPARKLES "  Magic item weighting", ImGuiTreeNodeFlags_SpanAvailWidth);
    if (open) {
        DrawMagicSettings(s, ctx.data);
        ImGui::TreePop();
    }
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("receipt");
    if (!s.result)
        ui::EmptyState(ICON_FA_COINS, "Choose your settings above, then generate.");
    else
        DrawReceipt(ctx, s);
    ui::EndCard();

    // Remember the settings once the user stops dragging/typing.
    if (s.config != s.savedConfig && !ImGui::IsAnyItemActive()) persist(s);
}

} // namespace MyApp
