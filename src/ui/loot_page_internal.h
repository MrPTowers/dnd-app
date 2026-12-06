#pragma once

// The Loot page's shared pieces (namespace MyApp::loot): its state and the functions its files call across.
// loot_page.cpp draws the page, keeps the presets and rolls the loot; loot_controls.cpp draws the controls and
// loot_result.cpp the rolled result.

#include "core/loot.h"
#include "core/loot_custom.h"
#include "ui/fivetools_store.h"
#include "ui/tools.h"

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

namespace MyApp::loot {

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

LootPageState& state();
void persist(LootPageState& s);
const dnd::LootConfig* matchingPreset(const LootPageState& s);
bool isBuiltIn(const std::string& name);
std::string withThousands(int value);
ImVec4 coinColor(const std::string& coin);
const char* coinName(const std::string& coin);
const char* itemTypeName(const dnd::Item& item);
int magicValue(const dnd::LootResult& r);
std::string resultAsText(const dnd::LootResult& r);
void generate(ToolContext& ctx, LootPageState& s);
void DrawItemCard(ToolContext& ctx, LootPageState& s);
void DrawReceipt(ToolContext& ctx, LootPageState& s);
void DrawPresetBar(LootPageState& s);
void DrawControls(ToolContext& ctx, LootPageState& s);
void DrawMagicSettings(LootPageState& s, FiveToolsStore& store);

} // namespace MyApp::loot
