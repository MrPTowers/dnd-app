#pragma once

// Campaigns stored in an Obsidian vault. A campaign is a folder in the vault (for example
// "Sagar/Campaigns/The Halting Problem"); the app keeps its data in "<folder>/DnD Toolbox/"
// as markdown notes with YAML frontmatter, readable and editable in Obsidian:
//
//   DnD Toolbox/Campaign.md            marks the folder as a linked campaign
//   DnD Toolbox/Characters/<Name>.json one file per character (the party); see core/character.h
//   DnD Toolbox/Encounters/<Name>.md   saved encounters (combatants as a markdown table)
//   DnD Toolbox/Loot Log.md            treasure found, one "## date - title" section each
//   DnD Toolbox/Handouts.json          notes and images revealed to players (core/handout.h)
//   DnD Toolbox/Party stash.json       the party's shared items and purse (core/party_stash.h)

#include "core/encounter.h"
#include "core/handout.h"
#include "core/macros.h"
#include "core/party_stash.h"
#include "core/storage.h"
#include "core/whispers.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

// ---- Vault helpers --------------------------------------------------------------------------

// True if `path` is an Obsidian vault (contains a .obsidian folder).
bool isObsidianVault(const std::string& path);

// Vaults Obsidian knows about, from its obsidian.json (%APPDATA% on Windows,
// ~/.config/obsidian on Linux, and the Windows user profiles when running under WSL).
// Paths are converted to this system's form and only existing folders are returned.
std::vector<std::string> detectObsidianVaults();

// "C:\Users\Me\Vault" -> "/mnt/c/Users/Me/Vault" (paths that aren't drive paths are returned as is).
std::string windowsPathToWsl(const std::string& path);

// Parses an obsidian.json document and returns the vault paths it lists.
std::vector<std::string> parseObsidianConfig(const std::string& json);

// Backups and archived copies of notes go in a hidden folder of the vault, so Obsidian's graph, search and quick
// switcher don't show them as duplicates (Obsidian skips folders whose names start with a dot).
inline constexpr const char* kVaultBackupFolder = ".dnd-toolbox/backups";
// Moves copies made before that into it: "DnD Toolbox Backups/<x>" -> "<backups>/<x>", and each campaign's
// "<campaign>/DnD Toolbox/Archive/<x>" -> "<backups>/<campaign>/Archive/<x>". A file already there with the same
// content is dropped; a different one gets " (2)". Returns how many files moved.
int moveBackupsOutOfGraph(const std::string& vaultRoot);

// Candidate campaign folders (relative to the vault, with '/' separators): folders that
// already contain "DnD Toolbox/Campaign.md", plus every folder directly inside a folder
// named "Campaigns". Sorted, no duplicates.
// `campaignsFolders` gets the folders named "Campaigns" themselves, empty ones too (#528).
std::vector<std::string> findCampaignFolders(const std::string& vaultRoot,
                                             std::vector<std::string>* campaignsFolders = nullptr);

struct VaultNoteRef {
    std::string title;        // file name without .md
    std::string relativePath; // from the vault root, '/' separators
};

// Notes whose "tags" property contains `tag` (e.g. "pc"), skipping .obsidian and the
// app's own "DnD Toolbox" folders.
std::vector<VaultNoteRef> findNotesWithTag(const std::string& vaultRoot, const std::string& tag);
// The app's list of PC notes (from its vault index, #463), so saving a character doesn't read the whole vault to find
// its note. Unset (tests), findNotesWithTag is used.
void setPcNoteSource(std::function<std::vector<VaultNoteRef>()> source);

// Makes a string safe as a note file name (no path separators or characters Obsidian or
// Windows reject). Never empty.
std::string safeNoteName(const std::string& name);

// The campaign page for players (the player site's Campaign tab): markdown sections of
// "DnD Toolbox/Player page.md" ("## Description", "## House rules", "## Schedule", "## Links").
struct PlayerPageInfo {
    std::string description, rules, schedule, links;
    bool empty() const { return description.empty() && rules.empty() && schedule.empty() && links.empty(); }
};
PlayerPageInfo parsePlayerPage(const std::string& text);
std::string playerPageText(const PlayerPageInfo& info);

// "[[Elm]]" / "[[Elm|the elf]]" -> "Elm"; anything else is returned trimmed.
std::string wikilinkTarget(const std::string& text);

// Spell slots for a class and level: full casters (bard, cleric, druid, sorcerer, wizard),
// half casters (paladin, ranger; artificer rounds up), third casters ("Eldritch Knight",
// "Arcane Trickster" in the class text) and warlock pact magic. 2014 half casters get no
// slots at level 1. Unknown classes get none.
struct StandardSlots {
    std::array<int, 9> slots{};
    int pactSlots = 0, pactLevel = 0;
};
StandardSlots standardSlots(const std::string& className, int level, int edition);

// Character level from a PC note's class line: "Warlock, The Fathomless (4)" -> 4. Multiclass
// lines add up ("Fighter (3), Wizard (2)" -> 5). 0 if there's no "(N)"; capped at 20.
int levelFromClassLine(const std::string& classLine);

// ---- Campaign data --------------------------------------------------------------------------

struct Character;

struct PartyMember {
    std::string name;
    std::string player;
    std::string className;
    int level = 1;
    int armorClass = 10;
    int maxHp = 10;
    int initiativeModifier = 0;
    int passivePerception = 10;
    std::string pcNote; // linked vault note title (without [[ ]]); empty if none

    // Spellcasting and class resources (#52)
    std::array<int, 9> slotsMax{}; // spell slots per level (1st..9th)
    std::array<int, 9> slotsUsed{};
    int pactSlots = 0, pactLevel = 0, pactUsed = 0; // warlock pact magic (short rest)
    struct Resource {
        std::string name; // "Rage"
        int max = 1;
        int used = 0;
        bool shortRest = false; // recharges on a short rest (else long rest)
        bool operator==(const Resource& o) const {
            return name == o.name && max == o.max && used == o.used && shortRest == o.shortRest;
        }
    };
    std::vector<Resource> resources;
    std::string spellList; // linked Spells page list name

    bool hasSpellSlots() const;
    void shortRest(); // pact slots and short-rest resources
    void longRest();  // everything

    std::string file; // absolute path once saved
    FileStamp stamp;  // as last read/written, for conflict detection
};

struct SavedEncounter {
    std::string name;
    std::string status = "planned"; // planned | in-progress | finished | template
    int round = 0;
    int activeIndex = -1;
    std::vector<Combatant> combatants;
    std::string notes; // free text below the combatant table, kept as written
    std::string map;   // the battle map it's fought on (#513), "" for none

    std::string file;
    FileStamp stamp;
};

struct LootLogEntry {
    std::string heading; // "2026-12-01 - Hoard CR 5-10 (4,509 gp)"
    std::vector<std::string> lines;
};

class Campaign {
public:
    // Opens (and with create=true, links) the campaign stored in vaultRoot/folder.
    static std::optional<Campaign> open(const std::string& vaultRoot, const std::string& folder, bool create,
                                        std::string* error = nullptr);

    const std::string& vaultRoot() const { return vaultRoot_; }
    const std::string& folder() const { return folder_; }
    std::string name() const;    // last component of the folder
    std::string dataDir() const; // <vault>/<folder>/DnD Toolbox

    // Session notes group code ("HP"), stored as "session-group" in Campaign.md.
    std::string sessionGroup() const;
    // Any property of Campaign.md ("" if missing), e.g. "folder-npc" layout overrides.
    std::string property(const std::string& key) const;
    // Sets (or with an empty value removes) a property of Campaign.md.
    bool setProperty(const std::string& key, const std::string& value, std::string* error = nullptr) const;
    bool setSessionGroup(const std::string& group, std::string* error = nullptr) const;

    // Characters ("Characters/<Name>.json"); old "Party/" notes are migrated on load.
    std::vector<Character> loadCharacters() const;
    // Saves (creating or renaming the file). Conflict if it changed on disk since `stamp`.
    // Also refreshes the summary in the character's PC note when it changed.
    SaveResult saveCharacter(Character& character, FileStamp& stamp, bool overwrite = false,
                             std::string* error = nullptr) const;

    // Party: the characters, seen as party members.
    std::vector<PartyMember> loadParty() const;
    // Saves a member into its character (creating one if new). Conflict if it changed on disk.
    SaveResult saveMember(PartyMember& member, bool overwrite = false, std::string* error = nullptr) const;
    bool removeMember(const PartyMember& member) const;

    // Encounters
    std::vector<SavedEncounter> loadEncounters() const;
    SaveResult saveEncounter(SavedEncounter& encounter, bool overwrite = false, std::string* error = nullptr) const;
    bool removeEncounter(const SavedEncounter& encounter) const;

    // Dice macros ("Dice Macros.md", a Name | Formula table)
    std::vector<DiceMacro> loadMacros() const;
    bool saveMacros(const std::vector<DiceMacro>& macros, std::string* error = nullptr) const;

    // Loot log
    bool appendLoot(const std::string& date, const std::string& title, const std::vector<std::string>& lines,
                    std::string* error = nullptr) const;
    std::vector<LootLogEntry> loadLootLog() const; // oldest first

    // Handouts revealed to players ("Handouts.json")
    std::vector<Handout> loadHandouts() const;
    bool saveHandouts(const std::vector<Handout>& handouts, std::string* error = nullptr) const;

    // The party stash ("Party stash.json", core/party_stash.h)
    PartyStash loadPartyStash() const;
    bool savePartyStash(const PartyStash& stash, std::string* error = nullptr) const;
    Whispers loadWhispers() const; // "Whispers.json" (#391)
    bool saveWhispers(const Whispers& whispers, std::string* error = nullptr) const;

private:
    void migratePartyNotes() const;
    void updatePcNote(const Character& c, const Character* before) const;

    std::string vaultRoot_;
    std::string folder_;
};

// Converters used by Campaign (exposed for tests).
std::string encounterNoteText(const SavedEncounter& encounter, const std::string& existingText = "");
SavedEncounter parseEncounterNote(const std::string& text, const std::string& name);
std::string partyMemberNoteText(const PartyMember& member, const std::string& existingText = "");
PartyMember parsePartyMemberNote(const std::string& text, const std::string& name);

} // namespace dnd
