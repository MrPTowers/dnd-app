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

namespace MyApp {

namespace loot {

// ---- State ---------------------------------------------------------------------------------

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

} // namespace loot

using namespace loot;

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
