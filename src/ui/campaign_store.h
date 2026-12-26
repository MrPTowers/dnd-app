#pragma once

#include "core/campaign.h"
#include "core/sessions.h"

#include <optional>
#include <string>
#include <vector>

namespace MyApp {

// The open campaign and its loaded data, shared by the Campaign page and the tools.
struct CampaignStore {
    std::optional<dnd::Campaign> campaign;
    std::vector<dnd::PartyMember> party;
    std::vector<dnd::SavedEncounter> encounters;
    std::vector<dnd::LootLogEntry> lootLog;
    std::vector<dnd::Handout> handouts; // revealed to players (handouts.cpp)
    dnd::PartyStash stash;              // the party's shared items and purse (#223)
    dnd::Whispers whispers;             // private DM <-> player chats (#391)

    // Vault-level information (refreshed with refreshVault()).
    std::vector<std::string> campaignFolders;
    std::vector<std::string> worlds;        // the vault's worlds, ones without campaigns too (#528)
    std::vector<dnd::VaultNoteRef> pcNotes; // from the vault index (tickVault)
    int pcNotesGeneration = -1;
    std::string pcNotesRoot;

    std::string sessionGroup; // session notes "group" code for this campaign (e.g. "HP")

    std::string error; // last problem opening or reading
    int generation = 0;

    bool active() const { return campaign.has_value(); }
    bool vaultConnected() const;

    // Opens the campaign saved in the settings (once).
    void ensureOpened();
    bool setVault(const std::string& path);
    bool open(const std::string& folder, bool link);
    void close();
    void reload();       // re-read party, encounters and loot log from the vault
    void refreshVault(); // re-scan campaign folders (and PC notes, on the next tickVault)
    void tickVault();    // every frame: PC notes from the vault index when it changed

private:
    bool attempted_ = false;
};

CampaignStore& campaigns();

// Tool integration (all no-ops returning false without an open campaign).
bool AddPartyToEncounter();                                                 // adds missing party members as PCs
bool SaveCurrentEncounter(const std::string& name, bool overwrite = false); // false + toast on failure
// Saves the current monsters (no PCs, fresh HP, no initiative) as an encounter template.
bool SaveEncounterTemplate(const std::string& name, bool overwrite = false);
// Saves a party member quietly (spell slots, resources); false + toast on failure.
bool UpdatePartyMember(const dnd::PartyMember& member);
dnd::PartyMember* FindPartyMember(const std::string& name);
// Spell slot pips (click to spend, right-click to restore); true if anything changed.
bool DrawSlotPips(dnd::PartyMember& m);
// Slots, pact magic, class resources, rests and the linked spell list (Campaign page).
void DrawMemberResources(dnd::PartyMember& m);
// Editor section for the party member dialog.
void DrawResourceEditor(dnd::PartyMember& m);
// Folder for a new note of `kind` ("npc", "monster", "session", "shop", "item"): a
// "folder-<kind>" property in the campaign's Campaign.md, else <campaign>/Sessions for
// sessions when it exists, else where notes of that kind already live, else a default. The world's own layout
// (world_settings.h) comes before all of that; for it, `at` is the note of the place it's made for, by title or path.
std::string LayoutFolder(const std::string& kind, const std::string& at = "");
bool AddLootToLog(const std::string& title, const std::vector<std::string>& lines);
// Saves the party stash (campaigns().stash); false + toast on failure.
bool SavePartyStash();
// Saves the whispers, and writes the ones not in a note yet to today's session note (hidden, under "### Whispers")
// when there is one; quietly, without a toast.
bool SaveWhispers();

// ---- Session notes (need the vault index) ----
std::vector<dnd::SessionNote> CampaignSessions(); // oldest first
// Suggested group code: initials of the campaign name ("The Halting Problem" -> "HP") if
// session notes use it, otherwise the most common group in the vault.
std::string SuggestSessionGroup();
bool SetSessionGroup(const std::string& group);
// Creates today's session note for the campaign; returns its path ("" on failure).
std::string CreateTodaySession();
// Appends a titled block to today's session note, or asks the user to create one or pick
// a recent note (DrawSessionAppendDialog shows that prompt).
void AppendToSession(const std::string& title, const std::vector<std::string>& lines);
void DrawSessionAppendDialog();
// Combat summary lines for the current encounter (combatants, outcome, party HP and
// conditions, loot logged today).
std::vector<std::string> CombatSummaryLines();

} // namespace MyApp
