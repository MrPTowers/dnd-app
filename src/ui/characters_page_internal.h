// Characters page internals shared by its files (characters_page.cpp and the characters_*.cpp tabs).

#pragma once

#include "core/campaign.h"
#include "core/character.h"
#include "core/dice_roller.h"
#include "core/invite.h"
#include "core/level_up.h"
#include "core/party_sync.h"
#include "core/player_sheet.h"
#include "core/storage.h"
#include "ui/textures.h"
#include "ui/tools.h"

#include "ui/file_picker.h"
#include <nlohmann/json.hpp>

#include <cstddef>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MyApp::chars {

constexpr const char* kPage = "characters";

struct SheetState {
    int generation = -1;      // campaign store generation the list was loaded for
    FilePicker pdfPicker;     // Export PDF: where to save it
    std::string pdfCharacter; // ...for this character
    std::vector<dnd::Character> characters;
    std::vector<dnd::FileStamp> stamps;
    std::string selected; // character name
    bool editing = false;
    bool dirty = false;
    double dirtyAt = 0;
    int hpAmount = 1;
    int maxHpChange = 0;      // the Max HP popup's value
    int xpAward = 0;          // the Award XP / Add XP popups' value
    bool xpLeveling = false;  // the campaign levels by XP (Campaign.md "leveling: xp"), else by milestone
    bool encumbrance = false; // the campaign tracks carried weight (Campaign.md "encumbrance: on")
    bool critDouble = false;  // crits roll double dice (Campaign.md "crit: double"), else max + roll
    std::string newSpell;
    std::string openSpell; // spell whose details are shown
    // Player pages
    std::map<std::string, std::vector<std::string>> playerRolls; // token -> latest rolls, newest first
    bool linksOn = true;                                         // Campaign.md "player-links" isn't "off" (#469)
    std::map<std::string, std::vector<dnd::PlayerRefusal>> playerRefusals; // token -> actions refused lately (#380)
    std::map<std::string, std::string> spellText;                          // "name|edition" -> details (markdown)
    std::map<std::string, std::optional<std::pair<dnd::CharacterEffect, bool>>> itemData; // "name|edition" -> effect
    std::map<std::string, bool> itemAttune;        // "name|edition" -> the 5etools item requires attunement
    std::map<std::string, std::string> itemRarity; // "name|edition" -> the 5etools item's rarity ("" = mundane)
    int inventoryView = 0;                         // 0 all items, 1 attunement
    std::map<std::string, std::vector<dnd::WildShape>> wildShapes; // druid "name|limit" -> the beasts allowed now
    std::map<std::string, std::string> conditionText;              // "name|edition" -> rules (5etools)
    double spellTextAt = 0;                                        // when the cache was started
    int actionFilter = 0;                                          // Actions tab chip (ActionFilter)
    struct SpellRow {
        bool found = false;
        std::string time, range, school, save, dice; // save: "DEX" for a saving throw spell
        bool attack = false;                         // a spell attack
        bool concentration = false;                  // its duration is "Concentration, ..."
        bool ritual = false;
        std::string components;    // "V, S, M (a pinch of salt)"
        std::string duration;      // "Concentration, up to 1 minute"
        dnd::SpellScaling scaling; // upcasting and cantrip growth
    };
    std::string pcPromptName;               // the PC note prompt's character
    int pcPromptLink = -1;                  // the existing PC note picked in it
    bool removePcNote = false;              // the Remove dialog's "also the PC note"
    std::string spellSearch, featureSearch; // filters on the Spells and Features tabs
    int d20Penalty = 0;                     // exhaustion (2024) on the sheet being drawn
    std::vector<int> recoverPick;           // slot levels picked for Arcane / Natural Recovery
    std::vector<std::string> partyEvents;   // this run's notable events for the party recap ("Icarus took a long rest")
    std::map<std::string, int> levelsAtStart;      // each character's level when this run first saw them
    std::string effectOfferFor;                    // the character offered built-in effects (after a cast)
    std::vector<dnd::CharacterEffect> effectOffer; // Bless, Rage... from the effect table
    std::string concCheckFor;                      // the character who must make a concentration save (after damage)
    int concCheckDc = 0;
    std::map<std::string, SpellRow> spellRows;            // "name|edition" -> the table's columns
    std::string levelUpSignature;                         // what the level-up data was built for
    std::map<std::string, std::string> subclassSpellsFor; // name -> what its subclass spells were granted for
    std::string portraitSignature;                        // what the portraits sent to the pages were built from
    double publishedAt = -1;
    int offlineChanges = 0;    // players' changes from while the app was closed, not yet announced
    FilePicker portraitPicker; // the DM choosing a portrait
    std::string portraitFor;   // ...for this character
    std::string detailKind,
        detailName;             // the details sidebar: "rule", "spell", "feature", "item", "attack", "condition"
    int detailEdition = 0;      // a spell's edition (0 = the character's)
    int detailLevel = 0;        // the slot level a spell's details are at (#495; 0 = its own)
    int detailItem = -1;        // the item's index (two can share a name); -1 = by name
    bool detailEditing = false; // the item's details as a form (the pencil)
    bool manageSpells = false;  // the Manage spells sidebar (in place of the rolls)
    std::string manageQuery, manageDetails;                         // its search; the spell row opened ("ed|name")
    int manageEdition = 0;                                          // 0 = both, else 2014 or 2024
    std::map<std::string, std::vector<dnd::ClassSpell>> classLists; // "ed|class" -> its spells
    std::size_t classListsAt = 0;                                   // the reference data size they were read at
    bool feedOpen = true;                                           // the roll feed beside the sheet
    int backgroundFilter = 0; // the Background tab's chips: all, background, characteristics, appearance
    int feedKind = 0;         // its filter: all, attacks, damage...
    // Party overview and the encounter sync
    bool partyView = false;
    bool partyWindow = false;
    std::map<std::string, dnd::CombatState> synced; // character name -> state at the last sync
    std::vector<std::string> pendingSave;           // characters changed by the encounter tracker
    double pendingAt = 0;
    // Joining by invite (core/invite.h), kept in <campaign>/DnD Toolbox/Invite.json
    dnd::CampaignInvite invite;
    std::string inviteFile;  // where it was read from ("" = no campaign)
    bool inviteOpen = false; // open the Invite players dialog
};

// Portrait downloads (D&D Beyond avatars), off the UI thread. Each address is tried once a session.
struct PortraitJobs {
    std::mutex mutex;
    std::set<std::string> started;                             // addresses
    std::vector<std::pair<std::string, std::string>> finished; // address, file in the characters folder ("" = failed)
};
constexpr const char* kAdvantageTip = "\nShift-click: advantage, Ctrl-click: disadvantage";

// The "New character" dialog: a builder slot with its rules, or a blank sheet.
struct NewCharacterForm {
    bool open = false;
    int mode = 0; // 0 = the player builds it step by step, 1 = a blank sheet
    std::string name, player;
    int edition = 2024;
    int level = 1;
    bool methods[4] = {true, true, true, true}; // builderMethods() order
    int books = 0;                              // 0 = all books, 1 = core books
    bool worldHomebrew = true, otherHomebrew = true;
    std::string joinRequest; // a player's request to build a new character (core/invite.h), accepted on Create
};

// HP changes on the sheet: Undo in the toast, and a concentration save after damage.
struct HpSnapshot {
    std::string name;
    int hp, tempHp, successes, failures;
    std::string concentration;
};

// Artificer infusions from the 5etools data (optional features of type "AI"), parsed once per data load.
struct InfusionInfo {
    std::string name, source, item, text; // item: what it can go in ("A suit of armor or a shield")
    int level = 0;                        // the Artificer level it needs
};

enum ActionFilter { kAll, kAttack, kAction, kBonus, kReaction, kOther, kLimited };

// characters_page.cpp
void DrawFeatureText(const std::string& text);
SheetState& state();
std::string signedText(int v);
void reload(SheetState& s);
void markDirty(SheetState& s);
void saveNow(SheetState& s, dnd::Character& c, std::size_t index, bool select = true);
// A campaign's rules for its pages (Campaign.md: leveling, encumbrance, crit).
struct PartyRules {
    bool xpLeveling = false, encumbrance = false, critDouble = false;
};
std::vector<dnd::PartySheet> buildPartySheets(SheetState& s, const std::vector<dnd::Character>& characters,
                                              const PartyRules& rules, bool open);
// A player's own background picture (#428), saved next to the character.
dnd::PlayerActionResult saveLookUpload(dnd::Character& c, const std::string& body);

// Player links of the campaigns that aren't open (#469, characters_links.cpp): they stay live.
bool LinksOn(const dnd::Campaign& campaign); // Campaign.md "player-links" isn't "off"
void QueueOtherCampaignAction(const std::string& token, const std::string& body); // a network action, not ours
void OtherCampaignsTick(SheetState& s, bool lanSharing);                          // apply their actions, publish
void AddOtherCampaignsTo(std::vector<dnd::PartySheet>& party);                    // for the network site
std::vector<dnd::Character> OtherCampaignCharacters();                            // for level-up data, portraits
std::optional<dnd::DiceRollResult> roll(const dnd::Character& c, const std::string& what, const std::string& rawFormula,
                                        std::vector<std::string>* playerRolls = nullptr, bool effects = true);
std::string upper(std::string text);
std::string d20(int bonus);
bool EditInt(const char* label, int& value, int min, int max, float width = 0);

// characters_edit.cpp
void DrawIdentity(SheetState& s, dnd::Character& c);
void DrawSnapshots(SheetState& s, dnd::Character& c, std::size_t index);
bool DrawCharacterSettings(dnd::Character& c);

// characters_header.cpp
const std::string& conditionRules(SheetState& s, const std::string& name, int edition);
void conditionTooltip(SheetState& s, const std::string& name, int edition);
void EditEffectFields(dnd::CharacterEffect& e, bool timed);
void offerEffects(SheetState& s, const dnd::Character& c, const std::string& name);
void OpenDetails(SheetState& s, const std::string& kind, const std::string& name, int edition = 0);
void DrawCombatNumbers(SheetState& s, dnd::Character& c, float dpi);
void DrawScores(SheetState& s, dnd::Character& c);
void DrawPlayState(SheetState& s, dnd::Character& c, float dpi);
void DrawStatusAndScores(SheetState& s, dnd::Character& c, float dpi);
void DrawSkills(SheetState& s, dnd::Character& c);
void DrawProficiencies(const dnd::Character& c);
void DrawSheetHeader(SheetState& s, dnd::Character& c, std::size_t index);

// characters_features.cpp
const std::vector<dnd::WildShape>& wildShapesFor(SheetState& s, const dnd::Character& c);
void EditList(SheetState& s, const char* label, std::vector<std::string>& list);
void DrawFeatures(SheetState& s, dnd::Character& c, ToolContext& ctx);
void DrawCompanions(SheetState& s, dnd::Character& c, ToolContext& ctx);

// characters_inventory.cpp
const std::optional<std::pair<dnd::CharacterEffect, bool>>& itemDataFor(SheetState& s, const std::string& name,
                                                                        int edition);
const std::vector<InfusionInfo>& infusionList();
const InfusionInfo* findInfusion(const std::string& name);
bool attunable(SheetState& s, const dnd::CharacterItem& item, int edition);
std::string rarityOf(SheetState& s, const dnd::CharacterItem& item, int edition);
std::string itemTypeLine(const dnd::CharacterItem& item, bool attune);
void DrawInventory(SheetState& s, dnd::Character& c);

// characters_actions.cpp
void DrawResourcePips(SheetState& s, int max, int& used, const char* id);
// An item's charges (a Wand, a Sending Stone): pips (a number field past 12) and when they come back.
void DrawItemCharges(SheetState& s, dnd::CharacterItem& item);
// Opens (or closes, when it's open) an inventory item's details; `edit` opens them as the form.
void OpenItemDetails(SheetState& s, const dnd::Character& c, std::size_t index, bool edit = false);
// The item the details sidebar shows, or nullptr.
dnd::CharacterItem* DetailItem(SheetState& s, dnd::Character& c);
// The item's details as a form, like D&D Beyond's Customize. True when something changed.
bool DrawItemForm(SheetState& s, dnd::Character& c, dnd::CharacterItem& item);
void DrawActions(SheetState& s, dnd::Character& c);

// characters_spells.cpp
void castRolls(const dnd::Character& c, const dnd::CharacterSpell& spell, int slotLevel,
               std::vector<std::string>* playerRolls = nullptr);
void castSpell(SheetState& s, dnd::Character& c, const dnd::CharacterSpell& spell, int slotLevel, int freeIndex = -1);
// The Cast button of a spell's row at slot level `at` (0: its own level), D&D Beyond style (#495): it spends that
// level's slot; a spell with its own uses or a linked resource also gets Free on its own level.
void drawCastControl(SheetState& s, dnd::Character& c, std::size_t idx, int at = 0);
// Whether the character has spell slots (its own or the pact's) of this level.
bool hasSlotLevel(const dnd::Character& c, int level);
const SheetState::SpellRow& spellRow(SheetState& s, const dnd::Character& c, const std::string& name, int edition = 0);
void DrawSpells(SheetState& s, dnd::Character& c, ToolContext& ctx);
void DrawManageSpells(SheetState& s, dnd::Character& c, ToolContext& ctx, float width);

// characters_background.cpp
nlohmann::json suggestedDetailsFor(SheetState& s, const dnd::Character& c);
void DrawBackground(SheetState& s, dnd::Character& c);
void DrawNotes(SheetState& s, dnd::Character& c);
void DrawDmTab(SheetState& s, dnd::Character& c); // DM notes and handouts (characters_dm.cpp)

// characters_party.cpp
void DrawSlotRecovery(SheetState& s, dnd::Character& c);
void SpendHitDie(dnd::Character& c, dnd::CharacterClass& k);
void DrawHitDiceBoxes(const dnd::Character& c, std::size_t index);
void SpendChosenHitDice(dnd::Character& c);
void ResetChosenHitDice(const dnd::Character& c);
void DrawPartyCards(SheetState& s, ToolContext& ctx, bool inWindow);
void DrawPartyStash(SheetState& s); // characters_stash.cpp (#382)
void DrawPlayerLink(SheetState& s, dnd::Character& c);
NewCharacterForm& newForm(); // the New character dialog's state
// Joining by invite (characters_invite.cpp).
void loadInvite(SheetState& s);
void saveInvite(SheetState& s);
bool takeJoinRequest(SheetState& s, const std::string& body); // false when it isn't a join request
std::string invitePagesJson(const SheetState& s);             // for the servers ("" = invites off)
void DrawInviteButton(SheetState& s);                         // under New character, with the pending count
void DrawInviteDialog(SheetState& s);

// characters_roll_feed.cpp
std::vector<dnd::FeedRoll> rollFeed();
void DrawRollFeed(SheetState& s, const dnd::Character& c, float width);

// characters_details.cpp
void DrawDetails(SheetState& s, dnd::Character& c, ToolContext& ctx, float width);

// The picture behind a character's sheet (#427): a bundled one, or the player's own upload (#428) saved next to the
// characters. Invalid when there is none.
Texture SheetPicture(const dnd::Character& c);

} // namespace MyApp::chars
