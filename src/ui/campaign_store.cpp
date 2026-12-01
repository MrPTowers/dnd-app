#include "ui/campaign_store.h"

#include "core/log.h"
#include "ui/app_state.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"

#include <algorithm>
#include <ctime>

namespace MyApp {

CampaignStore& campaigns() {
    static CampaignStore store;
    return store;
}

bool CampaignStore::vaultConnected() const { return dnd::isObsidianVault(settings().vaultPath); }

void CampaignStore::ensureOpened() {
    if (attempted_) return;
    attempted_ = true;
    if (!vaultConnected()) return;
    refreshVault();
    if (!settings().campaignFolder.empty()) open(settings().campaignFolder, false);
}

bool CampaignStore::setVault(const std::string& path) {
    if (!dnd::isObsidianVault(path)) {
        error = "That folder isn't an Obsidian vault (no .obsidian folder inside).";
        return false;
    }
    close();
    settings().vaultPath = path;
    settings().campaignFolder.clear();
    saveSettings();
    error.clear();
    refreshVault();
    dnd::log::info("Obsidian vault: " + path);
    return true;
}

bool CampaignStore::open(const std::string& folder, bool link) {
    std::string why;
    auto opened = dnd::Campaign::open(settings().vaultPath, folder, link, &why);
    if (!opened) {
        error = "Couldn't open " + folder + ": " + why;
        dnd::log::warning(error);
        return false;
    }
    campaign = std::move(opened);
    settings().campaignFolder = folder;
    saveSettings();
    error.clear();
    reload();
    if (link) refreshVault();
    dnd::log::info("Campaign: " + folder);
    return true;
}

void CampaignStore::close() {
    campaign.reset();
    party.clear();
    encounters.clear();
    lootLog.clear();
    ++generation;
}

void CampaignStore::reload() {
    if (!campaign) return;
    vaultStore().refreshSoon(); // the app may just have written notes
    party = campaign->loadParty();
    encounters = campaign->loadEncounters();
    lootLog = campaign->loadLootLog();
    ++generation;
}

void CampaignStore::refreshVault() {
    campaignFolders = dnd::findCampaignFolders(settings().vaultPath);
    pcNotes = dnd::findNotesWithTag(settings().vaultPath, "pc");
}

namespace {
std::string today() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
    return buffer;
}
} // namespace

bool AddPartyToEncounter() {
    CampaignStore& store = campaigns();
    if (!store.active() || store.party.empty()) return false;
    dnd::Encounter& e = CurrentEncounter();
    int added = 0;
    for (const dnd::PartyMember& m : store.party) {
        const bool present = std::any_of(e.combatants().begin(), e.combatants().end(),
                                         [&](const dnd::Combatant& c) { return c.name == m.name; });
        if (present) continue;
        dnd::Combatant c;
        c.name = m.name;
        c.isPlayer = true;
        c.initiativeModifier = m.initiativeModifier;
        c.maxHp = c.hp = m.maxHp;
        c.armorClass = m.armorClass;
        e.add(c);
        ++added;
    }
    e.sortByInitiative();
    Toast(added ? "Added " + std::to_string(added) + " party members" : "The whole party is already in the encounter",
          added ? ToastKind::Success : ToastKind::Info);
    return added > 0;
}

bool SaveCurrentEncounter(const std::string& name, bool overwrite) {
    CampaignStore& store = campaigns();
    if (!store.active()) return false;
    const dnd::Encounter& e = CurrentEncounter();
    dnd::SavedEncounter saved;
    // Saving under an existing name updates that note (keeping the user's notes below the table).
    const std::string safe = dnd::safeNoteName(name);
    for (const auto& existing : store.encounters)
        if (existing.name == safe) saved = existing;
    saved.name = safe;
    saved.combatants = e.combatants();
    saved.round = e.round();
    saved.activeIndex = e.activeIndex();
    saved.status = e.started() ? "in-progress" : (saved.status.empty() ? "planned" : saved.status);
    std::string error;
    const dnd::SaveResult result = store.campaign->saveEncounter(saved, overwrite, &error);
    if (result == dnd::SaveResult::Conflict) {
        Toast(
            "\"" + safe + "\" was changed in Obsidian. Reload the campaign, or save again to overwrite it.",
            ToastKind::Warning, [safe] { SaveCurrentEncounter(safe, true); }, "Overwrite");
        return false;
    }
    if (result == dnd::SaveResult::Error) {
        Toast("Couldn't save the encounter: " + error, ToastKind::Error);
        dnd::log::error("Saving encounter failed: " + error);
        return false;
    }
    store.reload();
    Toast("Saved \"" + safe + "\" to " + store.campaign->name(), ToastKind::Success);
    return true;
}

bool AddLootToLog(const std::string& title, const std::vector<std::string>& lines) {
    CampaignStore& store = campaigns();
    if (!store.active()) return false;
    std::string error;
    if (!store.campaign->appendLoot(today(), title, lines, &error)) {
        Toast("Couldn't update the loot log: " + error, ToastKind::Error);
        return false;
    }
    store.lootLog = store.campaign->loadLootLog();
    Toast("Added to the " + store.campaign->name() + " loot log", ToastKind::Success);
    return true;
}

} // namespace MyApp
