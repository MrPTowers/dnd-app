#pragma once

#include "core/campaign.h"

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

    // Vault-level information (refreshed with refreshVault()).
    std::vector<std::string> campaignFolders;
    std::vector<dnd::VaultNoteRef> pcNotes;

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
    void refreshVault(); // re-scan campaign folders and PC notes

private:
    bool attempted_ = false;
};

CampaignStore& campaigns();

// Tool integration (all no-ops returning false without an open campaign).
bool AddPartyToEncounter();                                                  // adds missing party members as PCs
bool SaveCurrentEncounter(const std::string& name, bool overwrite = false);  // false + toast on failure
bool AddLootToLog(const std::string& title, const std::vector<std::string>& lines);

} // namespace MyApp
