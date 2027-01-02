#pragma once

#include "core/calendar.h"
#include "core/cards.h"
#include "core/changelog.h"
#include "core/character.h"
#include "core/encounter.h"
#include "core/lan_server.h"
#include "core/player_view.h"
#include "core/quests.h"
#include "core/reference.h"
#include "core/rng.h"
#include "core/settings.h"
#include "core/talespire.h"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {
struct DifficultyResult;
struct RandomTable;
struct TableRollResult;
struct Monster;
struct NewWorld;
struct MapPlace;
struct SightGrid;
} // namespace dnd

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
struct PageInfo {
    std::string id, icon, label, subtitle;
};
std::vector<PageInfo> ListedPages(); // the sidebar's pages (for Home's tiles)
void DrawDCPage(ToolContext& ctx);
void DrawAbilityPage(ToolContext& ctx);
void DrawSpellPage(ToolContext& ctx);
void DrawNamePage(ToolContext& ctx);
void DrawEncounterPage(ToolContext& ctx);
void DrawLootPage(ToolContext& ctx);
void DrawSettingsPage(ToolContext& ctx);
// "What's new" after an update (changes since the last version the user saw).
void DrawWhatsNewDialog(ToolContext& ctx);
void DrawChangelog(const std::vector<dnd::ChangelogEntry>& entries); // version headings + notes
void ShowWhatsNew();                                                 // open it for the current version (screenshots)
void DrawCampaignPage(ToolContext& ctx);
void DrawCharactersPage(ToolContext& ctx);
void OpenCharacterSheet(const std::string& name);  // shown the next time the Characters page draws
void OpenNewCharacterDialog();                     // with OpenDdbImport, for a window that draws DrawCharacterDialogs
void DrawCharacterDialogs();                       // outside the Characters page
void AskForPcNote(const std::string& name);        // a new character: offer to create or link its PC note
std::vector<std::string> CampaignCharacterNames(); // the active campaign's characters
std::vector<std::string> CampaignPlayerNames();    // those with a player link
void RepublishPlayerPages();                       // send the player pages again soon
// Whispers (#391): the DM's inbox, a floating window opened from the top bar's envelope.
bool& WhispersOpen();
void DrawWhispersWindow();
void WhisperArrived(const std::string& character, const std::string& text); // a toast, and the badge
void OpenWhisperThread(const std::string& character);
std::string CharacterPortraitPath(const std::string& name); // "" when the character has none
// The open campaign's character sheet with this name, or null (the battle map's darkvision and carried lights, #503).
const dnd::Character* FindCampaignCharacter(const std::string& name);
// What the encounter needs from a character's sheet: AC with effects, the Wild Shape form ("" = none)
// and its companions. nullopt when there's no such character.
struct SheetCombatInfo {
    int armorClass = 10;
    std::string form;
    std::vector<dnd::Companion> companions;
};
std::optional<SheetCombatInfo> SheetCombatInfoFor(const std::string& name);
// Sets a companion's HP from the encounter (and saves the sheet). False when it isn't there.
bool SetCompanionHp(const std::string& owner, const std::string& companion, int hp, int tempHp);
// A hit in the encounter on a player character who is concentrating: their page shows the CON save DC (#390).
// Does nothing when the sheet isn't concentrating.
void RequestConcentrationSave(const std::string& name, int dc);
// Counts down the named character's effects by `rounds` (core passTime) and saves it; the effects that ended.
std::vector<std::string> TickCharacterEffects(const std::string& name, int rounds);
std::vector<std::string> PartyRecapLines(); // the party's recap for the session note (core partyRecap)
// Adds coins (cp, sp, ep, gp, pp) to each named character and `extra` to `extraTo`; saves them.
// Returns how many were saved.
int GiveCoinsToCharacters(const std::vector<std::string>& names, const std::array<int, 5>& each,
                          const std::string& extraTo, const std::array<int, 5>& extra);
std::string TakeCharacterToOpen();
// Runs `change` on the named character of the active campaign and saves it when `change` returns true.
// False when there's no such character.
bool WithCharacter(const std::string& name, const std::function<bool(dnd::Character&)>& change);
// Printable cards (core/cards.h): asks where to save the PDF (`name` + ".pdf"), then writes and opens it.
// CanPrintCards is false while a save dialog is already open or there's no file dialog.
void PrintCards(std::vector<dnd::PrintCard> cards, const std::string& name);
bool CanPrintCards();
void PrintCardsTick();    // once per frame
void OpenInviteDialog();  // the Characters page's Invite players dialog
void OpenPartyOverview(); // the Characters page's Party overview (--show party)
// The party stash (#383): gives an item, filled in from the 5etools data when it has it, to a character, or to the
// party stash when `to` is ""; saves it, with a log line and a toast. Nothing is paid. False when it couldn't.
bool GiveItem(const std::string& to, const std::string& name, int quantity = 1, int edition = 0);
// Adds coins (cp, sp, ep, gp, pp) to the party purse and saves it.
bool AddToPartyPurse(const std::array<int, 5>& coins);
// A "Give to..." icon button: a menu of the campaign's characters and the party stash (GiveItem).
void DrawGiveMenu(const char* id, const std::string& name, int quantity = 1, int edition = 0);
void OpenSheetTab(const std::string& id); // a character sheet tab: "actions", "spells", ..., "dm"
bool& SheetLookToOpen();                  // opens the selected sheet's Look editor (#425; screenshots)
void StartNewCharacter();                 // the Characters page makes a new character and opens it for editing
void DrawNotesPage(ToolContext& ctx);
void DrawDicePage(ToolContext& ctx);
// Shows a vault note (path relative to the vault) on the Notes page, scrolled to `heading` when it has one by that
// name (case ignored, #445).
void OpenNoteInBrowser(ToolContext& ctx, const std::string& path, const std::string& heading = "");
void SelectRelationsNote(const std::string& title); // the NPC graph's side panel on that note (#397)
// Back / forward navigation: the note open on the Notes page ("" = none) and showing one
// without switching pages.
std::string CurrentNotePath();
// Files of the vault went elsewhere (old path -> new path): the Notes page follows the ones it has shown.
void NoteFilesMoved(const std::map<std::string, std::string>& moved);
void ShowNotePath(const std::string& path);
// Same for the Reference page's entry, as an opaque key; ReferenceKeyName gives its name.
std::string CurrentReferenceKey();
void ShowReferenceKey(const std::string& key);
std::string ReferenceKeyName(const std::string& key);
void SelectNoteForBrowser(const std::string& path, const std::string& heading = ""); // select without navigating
void DrawGalleryPage(ToolContext& ctx);                                              // hidden developer page

// Quick actions used by the Home dashboard (results go to each tool and the roll history).
void QuickRollDC(ToolContext& ctx, int difficulty); // dnd::Difficulty as int
void QuickRollAbilities(ToolContext& ctx);
void QuickRollFormula(ToolContext& ctx, const std::string& formula); // like the Dice page (history, TaleSpire)
void DrawHomeTonight(ToolContext& ctx); // Home: today's session note, the timer and the current scene
void DrawHomeParty(ToolContext& ctx);   // Home: each character's HP and conditions; a click opens the sheet
void QuickGenerateNames(ToolContext& ctx);
void QuickGenerateLoot(ToolContext& ctx, bool hoard);
bool EncounterNextTurn(); // false if combat hasn't started
bool EncounterPreviousTurn();
void DemoEncounter(ToolContext& ctx);                   // sample combat for --demo
void OpenMonsterPicker(const std::string& search = ""); // opens the add-monster popup next frame
// Adds `count` copies of a bestiary monster (key "Goblin|MM") with average HP.
bool AddMonsterToEncounter(ToolContext& ctx, const std::string& key, int count);
// Registers the Encounter page's TaleSpire Symbiote events (following initiative). Once, at start.
void RegisterTaleSpireFollow();
void DrawNpcPage(ToolContext& ctx);
void DrawShopPage(ToolContext& ctx);
void DrawSlabsPage(ToolContext& ctx);               // TaleSpire slab library (slabs_page.cpp)
void DrawRelationsPage(ToolContext& ctx);           // NPC relationship graph (relations_page.cpp)
void DrawMusicPage(ToolContext& ctx);               // tracks from the vault's Music note (music_page.cpp)
void RecordMusicPlay(const std::string& trackName); // records a play for the current vault's Frequent list
// A track from the Music note, sent the two ways (#473): copied for the Discord bot (with the bot command from
// Settings), or opened on this PC (Spotify app, browser). Both count as a play.
void CopyMusicTrack(const std::string& name, const std::string& url);
void PlayMusicTrack(const std::string& name, const std::string& url);
// The status bar's Now playing (#472): the last track sent and its mood, with Next, Shuffle and Clear (which repeat
// the way it was sent: copied or played). Draws nothing before a track is sent; NowPlayingActive says whether it will.
// Music cues (#475): a toast offers the right mood in one click (never plays on its own). TickMusicCues runs each
// frame (combat started, a legendary creature in the fight); CueSceneMusic when a scene with music or an ambience
// preset (#476) starts.
void TickMusicCues();
void CueSceneMusic(const std::string& sceneTitle, const std::string& music, const std::string& ambience = "");
bool NowPlayingActive();
// Local ambience (#338, music_ambience.cpp): the Music tab's mixer over the vault's Audio/ folder.
void DrawAmbienceSection(float width);
void TickAmbience();           // each frame: lets go of sounds that faded out
int AmbienceLayersPlaying();   // loops playing now
std::string AmbienceSummary(); // their names, "rain, crowd"
void StopAmbience();           // fades them all out
// Ambience presets (#476), from the vault's "Ambience Presets" note. Starting one crossfades to it.
std::vector<std::string> AmbiencePresetNames();
bool StartAmbiencePreset(const std::string& name);
void DrawAmbienceStatus(float maxWidth); // status bar: the loops playing, with Stop (nothing when none)
void StartAmbienceForScreenshot(const std::string& name);       // --ambience: start the sound with this name
void ShowNowPlayingForScreenshot(const std::string& trackName); // --now-playing: as if copied, without the clipboard
void DrawNowPlaying(float maxWidth);
// The slab of a note: the note itself, or a slab note it links to (nullptr if none).
const dnd::Slab* FindSlabForNote(const std::string& notePath);
// Keeps a generated map's slab in the Slab library (#511), one note per map (Slab::source says which). A note that's
// there already is only updated with `replace`, and everything the user wrote in it stays. True when the library has
// this very slab.
bool KeepMapSlab(const dnd::Slab& slab, bool replace);
bool MapSlabKept(const dnd::Slab& slab, bool* older = nullptr); // `older`: a note with other code is there
// A map has a new name: its library entry follows it. Sources are "<campaign folder>/<map>".
void RenameMapSlab(const std::string& fromSource, const std::string& toSource);
// Copy (one button per part), and what was left out and the secret doors: the Slabs page's cards and the maps'.
bool DrawSlabCopy(const dnd::Slab& slab);
void DrawReferencePage(ToolContext& ctx);
void DrawTablesPage(ToolContext& ctx);
void DemoTables(ToolContext& ctx);
void DrawWorldPage(ToolContext& ctx);
void DrawWorldMaps(ToolContext& ctx); // Maps tab of the World page (world_maps.cpp)
// Where a note is on the vault's maps, for the Notes page.
struct NoteOnMap {
    std::string map;        // the map as it's called: "Atlas"
    std::string picture;    // its image; "" for a world map whose published picture doesn't have the note
    std::string place = {}; // what it's called there; "" when it's the town of this city map
    int pin = -1;           // the marker
    int number = 0;         // of a building
    bool hidden = false;    // from players
};
const std::vector<NoteOnMap>& NoteOnMaps(const std::string& notePath);
void ShowOnMap(ToolContext& ctx, const NoteOnMap& at);
bool TakeWorldMapsRequest();            // the World page opens its Maps tab
void DrawSessionTimer();                // the World page's session timer (also on the Session page)
void DrawSessionPage(ToolContext& ctx); // tonight's session dashboard (session_page.cpp)
// Pins for the Session page, kept in the open campaign (no-ops without one).
bool SessionPinned(const std::string& kind, const std::string& value);
void ToggleSessionPin(const std::string& kind, const std::string& value);
// Rolls loot with the Loot page's settings at a CR tier; returns a log title and fills the lines.
std::string RollLootForEncounter(ToolContext& ctx, int crTier, bool hoard, std::vector<std::string>& lines);
void DrawQuestLog(ToolContext& ctx);    // quests and faction standing card (quest_log.cpp)
std::vector<dnd::Quest> ActiveQuests(); // active quests of the open campaign
std::string PlayerCampaignJson();       // the players' campaign page (name, description, rules...), "{}" without one
std::string QuestBoardJson();           // the players' quest board (dnd::questBoardJson), "[]" without one
// A player's note on a quest shown to them; false (with a toast) if it couldn't be added.
bool AddPlayerQuestNote(const std::string& quest, const std::string& who, const std::string& text);
void DemoWorld(ToolContext& ctx);
// Tables (vault, 5etools) by name / name part, for the World page generators.
std::vector<const dnd::RandomTable*> FindTables(const std::string& nameContains);
// Rolls on a table by exact name (nested tables resolved); nullopt if there's no such table.
std::optional<dnd::TableRollResult> RollNamedTable(ToolContext& ctx, const std::string& name);
bool ReferenceHas(const std::string& name);        // an entry with this name exists (data loaded)
void OpenReferenceByName(const std::string& name); // first entry with this name
// A Reference entry by kind and name (the 2024 version for edition 2024); nullptr while the data loads.
const dnd::RefEntry* FindReferenceEntry(dnd::RefKind kind, const std::string& name, int edition);
const dnd::ReferenceData* LoadedReference(); // nullptr while the data loads
void ReloadReference();                      // after the 5etools data changes
void DemoReference();                        // sample entry for --demo
// Command palette lookups: "ref: grappled", "spell: fire", or any 3+ letter query.
// Returns label + reference link pairs (best matches first).
std::vector<std::pair<std::string, std::string>> ReferenceLookups(const std::string& query, std::size_t limit);
// Shows a page next frame (for code without a ToolContext).
void RequestPage(const std::string& id);
// Opens a reference link ("spell:Fireball|XPHB", "condition:Grappled|") on the Reference page.
void OpenReferenceLink(const std::string& link);
// Same, without switching pages (the Reference page shows it when opened).
void QueueReferenceLink(const std::string& link);
// Adds a spell to the Spells page's current list (toast on success / failure).
bool AddSpellToCurrentList(const std::string& spell);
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
// Settings > Move or share a campaign (#405, move_share.cpp).
void DrawMoveOrShare();
void ShowMoveOrShare(const std::string& what); // "export", "export:co-dm", "import:<zip>" (screenshots)
void DrawVaultSettings(ToolContext& ctx);
// Settings > Vault health (#450).
void DrawVaultHealth(ToolContext& ctx);
void KeepTagIndexCounts(); // once a frame, by the shell: Tags.md's note counts follow the vault (#526)
// The note that links to every route and map note (#549, map_route_window.cpp).
void WantRoutesNote(); // a route or a map note was just saved: make it if there's none
void KeepRoutesNote(); // once a frame, by the shell: its links follow the vault
// Problem reports (#461, ui/reports_ui.cpp).
void SavePlayerReport(const std::string& character, const std::string& actionJson);
void OpenProblemReport(const std::string& view); // captures the window, then opens "Report a problem"
void DrawProblemReportWindow();                  // once a frame, by the shell
int ProblemReportCount();
int NewProblemReportCount(); // not seen on the Reports page yet (the sidebar's badge)
void DrawReportsPage(ToolContext& ctx);
void DrawHomebrewSettings(ToolContext& ctx);

// The world's own homebrew file (homebrew_page.cpp).
void DrawHomebrewPage(ToolContext& ctx);
std::string WorldHomebrewText(); // its JSON for the data loaders ("" when it's empty)
void AddWorldHomebrewSource(std::map<std::string, std::string>& sources);
void WorldHomebrewTick();
int WorldHomebrewVersion(); // changes whenever the file's content does
bool WorldHomebrewHas(const std::string& prop,
                      const std::string& name); // reloads the 5etools data and Reference when the file changes

// Draws a ```statblock block as a card with "Add to encounter"; false if it can't be parsed.
bool DrawStatblockCard(const std::string& yaml);

// The encounter in progress (shared with autosave and campaigns).
dnd::Encounter& CurrentEncounter();

// Player View (player_view_window.cpp).
bool& PlayerViewOpen();
void DrawPlayerViewWindow();   // each frame
void DrawPlayerViewControls(); // inside the top bar popup
void ShowHandout(const std::string& absolutePath);
// A text handout (already player-safe markdown) in the Player View.
void ShowTextHandout(const std::string& title, const std::string& text);
// Tonight's scenes in the Session Prep note at `prepPath` (session_scenes.cpp): the planner.
void DrawSessionScenes(ToolContext& ctx, const std::string& prepPath);
void DrawCurrentScene(const std::string& prepPath); // Home: the scene being played, with Done, next scene
// Revealed handouts (handouts.cpp): the players' library, kept with the campaign.
// Reveal controls for a note (inside the note's Player handout popup): who sees it, Update, Show now.
void DrawNoteRevealControls(const std::string& notePath, const std::string& title, const std::string& safeText);
// Keeps an image in the players' handouts (everyone), or shows it again if it's there.
void RevealImageHandout(const std::string& absolutePath, bool showNow);
// One character's handouts (the sheet's DM tab): send a vault note, an image or a few lines to them only
// (opened on their page right away), and the ones they see, with Show now and Hide from them.
void DrawCharacterHandouts(const std::string& character);
// The revealed handouts with who sees them, Show now and Hide (Player View controls).
void DrawRevealedHandouts();
// Keeps a text handout for everyone (made player-safe), updating the one shared before under the same
// `key` (e.g. "<session note>#Recap"); `showNow` pops it open on the players' pages.
// The Encounter page's battle map (battle_map_view.cpp).
void DrawBattleMap(dnd::Encounter& encounter);
// The Maps page (#513): the saved maps, new and generated ones, their layout and exports. A saved encounter's map
// (#513): the one open in the Encounter page's battle map ("" for none), and opening one there.
void DrawMapsPage(ToolContext& ctx);
std::string BattleMapInEncounter();
void OpenBattleMapInEncounter(const std::string& name);
void SendBattleMapToEncounter(const std::string& name); // the same, and shows it there
const std::vector<std::string>& BattleMapNames();       // the open campaign's, none without one
// A building's battle map in the open campaign (core/building_maps.h, #264), "" when it has none that's still there.
std::string BattleMapFor(const std::vector<std::string>& files);
// Its choice in a dropdown. True when `files` changed.
bool BattleMapChoice(const char* id, std::vector<std::string>& files, float width);
// The map maker's file of a published map gets its place's battle maps, so that publishing again keeps them.
void KeepBattleMapsInMapFile(const std::string& picture, const dnd::MapPlace& place);
void FollowBattleMapRename(const std::string& from, const std::string& to); // in every map, by their files
void RequestEncounterMapView(); // the Encounter page shows its battle map (encounter_page.cpp)
// The map open on the Encounter page (nullptr when none), and its image's size in pixels (0 when it can't be read).
const dnd::BattleMap* OpenBattleMap(int* width = nullptr, int* height = nullptr);
// A player moved their character's token: only an existing token, onto a cell of the image that isn't fogged.
bool MoveBattleMapToken(const std::string& name, int col, int row);
// Line of sight for players (#504): what the party's tokens see on the open map (null when it's off; it also adds
// to what they've explored), one player's own view for their page ("" for none), and a player opening or closing an
// unlocked door next to their token (the refusal, or "").
const dnd::SightGrid* BattleMapPartySight();
std::string BattleMapPlayerSightJson(const std::string& name);
std::string ToggleBattleMapDoor(const std::string& name, double x, double y);
// The open generated map as a reference for the DM's Symbiote (#510): {name, v, w, h, rooms: [{n, name, key, x, y}]}
// (x, y as a fraction of the picture), or null; it also hands the Symbiote link the picture when it changes.
nlohmann::json BattleMapSymbioteReference();
// The Encounter page's battle map view with the saved map `name` open, and a tool picked ("walls", "fog"...; for
// screenshots, --show battlemap:<name>[:<tool>[@<see as>]]).
void ShowBattleMap(const std::string& name, const std::string& tool = "");
void RequestBattleMapOpen(const std::string& name, const std::string& tool); // the battle map half of it
// The Maps page with the saved map `name` open (#513), or "generate" with "<seed>[+create]" (--show maps:<name>[:...]).
void RequestMapsOpen(const std::string& name, const std::string& tool = "");
// The map maker (#260, map_maker_*.cpp): the Maps page's World maps tab.
void DrawMapMaker(ToolContext& ctx);
void MapMakerTick();     // once a frame: saves the open map
void MapMakerSave();     // now, when the app closes
void MapMakerClose();    // saved and closed: files are about to move
bool WorldMapsShown();   // the Maps page shows its World maps tab, or the editor
bool MapMakerFills();    // the editor takes the whole window
void MapMakerLeave();    // another page: the window is the app's again, and the map stays open
bool MapMakerUndo();     // Ctrl+Z while the editor shows; false when it doesn't
bool MapMakerTookEsc();  // this frame's Esc was for the editor
void ShowWorldMapsTab(); // on the Maps page, the next time it's drawn
// The map `name` in the editor ("new" = the New map dialog) with a tool ("terrain", "guide"...; "+full", "+publish"),
// for --show worldmap:<name>[:<tool>].
void RequestWorldMapOpen(const std::string& name, const std::string& tool = "");
bool& BattleMapShown(); // "Show the battle map" on the Player View (player_view_window.cpp)
// Campaign stats (campaign_stats.cpp): a roll from the history, a kill, coins received (copper).
void RecordRollStats(const std::string& text);
void RecordKill(const std::string& who);
void RecordGold(const std::string& who, long long copper);
std::string CampaignStatsPageJson(); // for the players' Campaign tab
void DrawCampaignStats();            // the Campaign page card
// A stored in-game date ("1-01-14 08:00") in the world calendar's words; as stored without a calendar.
std::string FormatGameDate(const std::string& stored);
// The world calendar (invalid when the vault has none), its note, and the campaign's in-game date (#399).
// Zoom (#406): sets the zoom (0.8 .. 1.5, saved) and re-applies the theme; ReapplyTheme after a theme or zoom change.
void RequestZoom(float zoom);
void ReapplyTheme();
const dnd::Calendar& WorldCalendar();
void OpenCalendarEditor(int tab = 0); // tab 2 = Holidays; the calendar editor (months, weekdays, holidays), on the
                                      // World page's Calendar tab
std::string WorldCalendarPath();
dnd::GameTime CampaignGameTime();
// A session note was just made (#454): its in-game span starts at the campaign's date (or the timer's start).
void StampNewSessionNote(const std::string& path);
// The world's Timeline note: a note called "Timeline" beside the calendar note, else anywhere ("" = none).
std::string WorldTimelinePath();
// The world timeline (#399): an overview strip and a vertical rail, from the Timeline note (World page tab, #435).
void DrawWorldTimeline(ToolContext& ctx);
// The Campaign page's timeline card: the overview strip; a date or "Open timeline" goes to the World tab (#435).
void DrawCampaignTimelineStrip(ToolContext& ctx);
// True once after the Campaign strip asked for the World page's Calendar > Timeline (#449).
bool TakeWorldTimelineRequest();
// Shows the World page's Calendar > Timeline next time it's drawn, searching for `search` ("" = everything).
// "New campaign" (#440): opens the dialog; draw it where it was opened from.
// `parent`: the "Campaigns" folder it goes in ("" = the open campaign's).
void OpenNewCampaignDialog(const std::string& parent = "");
// The open campaign's character files, without ".json".
std::vector<std::string> CampaignCharacterFiles();
void DrawNewCampaignDialog();
// "New world" (#441): opened from anywhere, drawn once by the application.
void OpenNewWorldDialog();
void DrawNewWorldDialog(ToolContext& ctx);
void DrawNewWorldCalendar(dnd::NewWorld& world); // its "Make a calendar" and numbers
// "New vault" and "Save vault as a template" (#527): opened from anywhere, drawn once by the application.
void OpenNewVaultDialog();
void OpenSaveVaultTemplateDialog();
void StartNewVaultForm();   // the same form inside another window (the setup)
bool DrawNewVaultForm();    // true when it's finished or given up
void DrawCampaignChooser(); // the campaigns to open, and New campaign and New world
void DrawVaultDialogs();
void RequestWorldTimeline(const std::string& search = "", bool today = false); // today: scroll to the Today marker
// "Add to timeline" (#400): a button and its popup, writing what happened under today's in-game date in the
// Timeline note (in the party's group), Session page.
// `when`: the in-game day to write under (default: today's); `prefill`: the text it starts with (#449).
void DrawAddToTimeline(const dnd::GameTime* when = nullptr, const std::string& prefill = "");
void ShareTextHandout(const std::string& title, const std::string& markdown, const std::string& key, bool showNow);
// The players' pages: everyone's handouts for the view, one character's for their sheet, images by id.
std::string HandoutsPageJson(const std::string& character);
// Reference collections for the player pages (dnd::collectionsPageJson): character "" = the ones shared with
// everyone, else the ones shared with that character by name.
std::string CollectionsPageJson(const std::string& character);
std::map<std::string, std::string> HandoutImages();
// "Route on a map" for the travel calculator (World page). `image` preselects a map file.
void OpenMapRoute(const std::string& image = "");
// Draws the window while open; returns true (and sets `miles`) when a route is sent to travel.
bool DrawMapRouteWindow(float* miles);
// Journey days passed since the last call (Next day in the route window), for the World clock.
int TakeJourneyDays();
void ClearHandout(); // also stops showing a journey map
// The journey map on the Player View (route window, Journey mode).
void ShowJourneyMap(const dnd::PlayerJourney& journey);
void UpdateJourneyMap(const dnd::PlayerJourney& journey); // only while it's shown
bool JourneyMapShown();
void StopPlayerViewSharing(); // at exit
void StartPlayerViewSharing();
void DrawSharingHelp(); // for a phone that can't open the page, and the Windows firewall fix
void DrawInviteLink();  // the open campaign's invite: its code, links and QR code
// Players' sheet pages on the same server: "http://192.168.1.20:8650/" ("" while sharing is off),
// the sheets to serve by token, and what players did on them since the last call.
std::string PlayerSharingBaseUrl();
void SetPlayerParty(std::vector<dnd::PartySheet> party);
void SetLevelUpData(std::shared_ptr<const std::string> json);  // core/level_up.h, for the player pages' Level up
void SetPortraitData(std::shared_ptr<const std::string> json); // dnd::portraitsJson(), for the player pages
void SetRollFeed(std::string json);
void SetGroupFeeds(std::map<std::string, std::string> feeds); // campaigns that aren't open (#469)
void DrawPlayerLinksSettings();                               // Settings > Player links (#469)
void SetInviteData(std::string json); // core/invite.h invitePageJson() for the join page ("" = invites off)
std::vector<std::pair<std::string, std::string>> TakePlayerActions(); // token, JSON body
void DrawQrCode(const std::string& text, float size);                 // a QR code (white square)
// Once per frame: keeps the characters in step with the encounter tracker (HP, conditions),
// applies what players did on their sheet pages and keeps those pages current.
void CharactersTick();
void DrawPartyWindow(ToolContext& ctx); // the popped-out party overview, while open
// Encounter setups (encounters planned ahead, in the campaign or the world): the window, drawn every frame while
// open, and the Reference's "Add to... > An encounter setup" submenu for a monster.
// Writes `text` to `path` (atomically). On failure a toast says "Couldn't save <what>: <error>" and it returns false.
bool SaveOrToast(const std::string& path, const std::string& text, const std::string& what);
// Writes a new note at vault-relative `rel`, has the vault index pick it up and toasts "Created <rel>" (or the error).
bool CreateVaultNote(const std::string& rel, const std::string& text);
// Encounter difficulty colors (green to red by tier; muted when unrated, rating -1) and the rating chip ("Easy",
// "No monsters"), for the rules edition.
unsigned int DifficultyColorU32(int rating, int edition);
void DifficultyChip(const dnd::DifficultyResult& r, int edition);
void OpenEncounterSetups();
void DrawEncounterSetupsWindow(ToolContext& ctx);
bool EncounterSetupsAvailable();
void DrawAddToSetupMenu(const dnd::Monster& m);

// Adds a line to the combat log while combat is running.
void LogCombatEvent(const std::string& text);
// A player's initiative from their page: sets the PC's initiative in the encounter and re-sorts it,
// before combat starts. False when the character isn't in it or combat is running.
bool SetEncounterInitiative(const std::string& name, int value);
// A player's attack roll against combatant `targetId`: checked against its AC (with its effects); a
// natural 20 always hits (critical), a natural 1 always misses. "Hit Goblin 2", "Critical hit on
// Goblin 2", "Miss Goblin 2"; "" when the target isn't in the encounter.
std::string CheckPlayerAttack(const std::string& who, int targetId, int total, bool natural20, bool natural1);
// A player's damage to combatant `targetId`, listed on the encounter page for the DM to apply
// (resistances by `type`) or dismiss. The target's player-facing name, or "" when it isn't there.
std::string QueuePlayerDamage(const std::string& who, int targetId, int amount, const std::string& type);

// "Round 3 - Goblin 2's turn" while combat is running, empty otherwise.
std::string EncounterStatusLine();

} // namespace MyApp
