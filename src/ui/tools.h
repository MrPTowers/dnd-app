#pragma once

#include "core/encounter.h"
#include "core/rng.h"
#include "core/settings.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace MyApp {

struct FiveToolsStore;

// Everything a tool page needs from the application. Passed to every Draw*Page function.
struct ToolContext {
    dnd::Rng& rng;
    FiveToolsStore& data;
    dnd::Settings& settings;
    float dpiScale;
    std::function<void(const char* pageId)> navigate; // switch the main area to another page
};

// Tool pages draw their content into the current window (a page or a pop-out window).
void DrawHomePage(ToolContext& ctx);
void DrawDCPage(ToolContext& ctx);
void DrawAbilityPage(ToolContext& ctx);
void DrawSpellPage(ToolContext& ctx);
void DrawNamePage(ToolContext& ctx);
void DrawEncounterPage(ToolContext& ctx);
void DrawLootPage(ToolContext& ctx);
void DrawSettingsPage(ToolContext& ctx);
void DrawCampaignPage(ToolContext& ctx);
void DrawNotesPage(ToolContext& ctx);
void DrawDicePage(ToolContext& ctx);
// Shows a vault note (path relative to the vault) on the Notes page.
void OpenNoteInBrowser(ToolContext& ctx, const std::string& path);
void SelectNoteForBrowser(const std::string& path); // select without navigating
void DrawGalleryPage(ToolContext& ctx);             // hidden developer page

// Quick actions used by the Home dashboard (results go to each tool and the roll history).
void QuickRollDC(ToolContext& ctx, int difficulty); // dnd::Difficulty as int
void QuickRollAbilities(ToolContext& ctx);
void QuickGenerateNames(ToolContext& ctx);
void QuickGenerateLoot(ToolContext& ctx, bool hoard);
bool EncounterNextTurn(); // false if combat hasn't started
bool EncounterPreviousTurn();
void DemoEncounter(ToolContext& ctx);                   // sample combat for --demo
void OpenMonsterPicker(const std::string& search = ""); // opens the add-monster popup next frame
// Adds `count` copies of a bestiary monster (key "Goblin|MM") with average HP.
bool AddMonsterToEncounter(ToolContext& ctx, const std::string& key, int count);
void DrawNpcPage(ToolContext& ctx);
void DrawShopPage(ToolContext& ctx);
void DrawReferencePage(ToolContext& ctx);
// Shows a page next frame (for code without a ToolContext).
void RequestPage(const std::string& id);
// Opens a reference link ("spell:Fireball|XPHB", "condition:Grappled|") on the Reference page.
void OpenReferenceLink(const std::string& link);
// Spells prepared today on the Spells page, if `listName` is its current list.
std::vector<std::string> PreparedSpellsFor(const std::string& listName);
// "Save as NPC note" dialog (Names and NPC pages): `lines` are appended to the note body and
// `properties` set in its frontmatter.
void OpenNpcNoteDialog(const std::string& name, const std::vector<std::string>& lines = {},
                       const std::vector<std::pair<std::string, std::string>>& properties = {});
void DrawNpcNoteDialog(ToolContext& ctx);
// "Reorganize vault" window (Settings > Obsidian vault). `tick` pre-selects folders.
void OpenReorganizeWindow(const std::vector<std::string>& tick = {});
void DrawReorganizeWindow(ToolContext& ctx);
void DemoLoot(ToolContext& ctx); // sample hoard for --demo
void DemoDice(ToolContext& ctx); // sample rolls for --demo
void DemoShop(ToolContext& ctx); // sample shop for --demo
void DemoNpc(ToolContext& ctx);  // sample NPC for --demo

// Settings sections.
void DrawDataSettings(ToolContext& ctx);
void DrawVaultSettings(ToolContext& ctx);

// Draws a ```statblock block as a card with "Add to encounter"; false if it can't be parsed.
bool DrawStatblockCard(const std::string& yaml);

// The encounter in progress (shared with autosave and campaigns).
dnd::Encounter& CurrentEncounter();

// "Round 3 - Goblin 2's turn" while combat is running, empty otherwise.
std::string EncounterStatusLine();

} // namespace MyApp
