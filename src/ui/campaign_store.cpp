#include "ui/campaign_store.h"
#include "core/clock.h"

#include "core/reorganize.h"
#include "core/sessions.h"
#include "core/statblock.h"

#include "core/log.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_settings.h"
#include "ui/world_view.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>

namespace MyApp {

CampaignStore& campaigns() {
    static CampaignStore store;
    return store;
}

bool CampaignStore::vaultConnected() const { return RecentIsObsidianVault(settings().vaultPath); } // every frame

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
    handouts.clear();
    stash = {};
    whispers = {};
    ++generation;
}

void CampaignStore::reload() {
    if (!campaign) return;
    vaultStore().refreshSoon(); // the app may just have written notes
    sessionGroup = campaign->sessionGroup();
    party = campaign->loadParty();
    encounters = campaign->loadEncounters();
    lootLog = campaign->loadLootLog();
    handouts = campaign->loadHandouts();
    stash = campaign->loadPartyStash();
    whispers = campaign->loadWhispers();
    ++generation;
}

void CampaignStore::refreshVault() {
    // Backup copies made in the open (by older versions) move to the hidden backups folder, once per vault.
    static std::string tidied;
    if (tidied != settings().vaultPath) {
        tidied = settings().vaultPath;
        if (const int moved = dnd::moveBackupsOutOfGraph(tidied))
            dnd::log::info("Moved " + std::to_string(moved) + " backup copies to " + dnd::kVaultBackupFolder +
                           " (out of Obsidian's graph)");
    }
    std::vector<std::string> campaignsFolders;
    campaignFolders = dnd::findCampaignFolders(settings().vaultPath, &campaignsFolders);
    worlds = dnd::worldsOf(campaignsFolders);
    pcNotesGeneration = -1; // from the vault index on the next tick (#463)
}

void CampaignStore::tickVault() {
    static const bool hooked = [] {
        dnd::setPcNoteSource([] { return campaigns().pcNotes; });
        return true;
    }();
    (void)hooked;
    const VaultStore& vs = vaultStore();
    if (!vs.ready()) return;
    const dnd::VaultIndex& index = vs.index();
    if (index.generation() == pcNotesGeneration && index.root() == pcNotesRoot) return;
    pcNotesGeneration = index.generation();
    pcNotesRoot = index.root();
    // Notes tagged pc in their properties, as findNotesWithTag finds them, from the index instead of the disk.
    pcNotes.clear();
    for (const auto& n : index.notes()) {
        if (("/" + n.path).find("/DnD Toolbox/") != std::string::npos) continue; // the app's own files
        if (std::find(n.tags.begin(), n.tags.end(), "pc") == n.tags.end()) continue;
        pcNotes.push_back({n.title, n.path});
    }
    std::sort(pcNotes.begin(), pcNotes.end(),
              [](const dnd::VaultNoteRef& a, const dnd::VaultNoteRef& b) { return a.title < b.title; });
}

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

namespace {
bool saveEncounter(const std::string& name, bool overwrite, bool asTemplate) {
    CampaignStore& store = campaigns();
    if (!store.active()) return false;
    const dnd::Encounter& e = CurrentEncounter();
    dnd::SavedEncounter saved;
    // Saving under an existing name updates that note (keeping the user's notes below the table).
    const std::string safe = dnd::safeNoteName(name);
    for (const auto& existing : store.encounters)
        if (existing.name == safe) saved = existing;
    saved.name = safe;
    saved.map = BattleMapInEncounter(); // the map it's fought on (#513)
    if (asTemplate) {
        saved.combatants = dnd::templateCombatants(e.combatants());
        saved.round = 0;
        saved.activeIndex = -1;
        saved.status = "template";
    } else {
        saved.combatants = e.combatants();
        saved.round = e.round();
        saved.activeIndex = e.activeIndex();
        saved.status = e.started() ? "in-progress" : (saved.status.empty() ? "planned" : saved.status);
    }
    std::string error;
    const dnd::SaveResult result = store.campaign->saveEncounter(saved, overwrite, &error);
    if (result == dnd::SaveResult::Conflict) {
        Toast(
            "\"" + safe + "\" was changed in Obsidian. Reload the campaign, or save again to overwrite it.",
            ToastKind::Warning, [safe, asTemplate] { saveEncounter(safe, true, asTemplate); }, "Overwrite");
        return false;
    }
    if (result == dnd::SaveResult::Error) {
        Toast("Couldn't save the encounter: " + error, ToastKind::Error);
        dnd::log::error("Saving encounter failed: " + error);
        return false;
    }
    store.reload();
    Toast("Saved " + std::string(asTemplate ? "template " : "") + "\"" + safe + "\" to " + store.campaign->name(),
          ToastKind::Success);
    return true;
}
} // namespace

bool SaveCurrentEncounter(const std::string& name, bool overwrite) { return saveEncounter(name, overwrite, false); }

dnd::PartyMember* FindPartyMember(const std::string& name) {
    for (auto& m : campaigns().party)
        if (m.name == name) return &m;
    return nullptr;
}

bool UpdatePartyMember(const dnd::PartyMember& member) {
    CampaignStore& store = campaigns();
    if (!store.active()) return false;
    dnd::PartyMember copy = member;
    std::string error;
    const dnd::SaveResult result = store.campaign->saveMember(copy, false, &error);
    if (result == dnd::SaveResult::Conflict) {
        Toast(
            member.name + " changed in Obsidian - reload the campaign before changing slots", ToastKind::Warning,
            [] { campaigns().reload(); }, "Reload");
        return false;
    }
    if (result == dnd::SaveResult::Error) {
        Toast("Couldn't save " + member.name + ": " + error, ToastKind::Error);
        return false;
    }
    if (dnd::PartyMember* m = FindPartyMember(member.name)) *m = copy; // keeps the new file stamp
    return true;
}

bool SaveEncounterTemplate(const std::string& name, bool overwrite) { return saveEncounter(name, overwrite, true); }

bool SavePartyStash() {
    auto& c = campaigns();
    if (!c.active()) return false;
    std::string error;
    if (c.campaign->savePartyStash(c.stash, &error)) return true;
    Toast("Couldn't save the party stash: " + error, ToastKind::Error);
    return false;
}

bool SaveWhispers() {
    auto& c = campaigns();
    if (!c.active()) return false;
    // Today's session note, when there is one: the whispers not written yet go under "### Whispers".
    std::vector<std::size_t> fresh;
    for (std::size_t i = 0; i < c.whispers.list.size(); ++i)
        if (!c.whispers.list[i].inNote) fresh.push_back(i);
    if (!fresh.empty() && !c.sessionGroup.empty() && vaultStore().ready()) {
        for (const auto& s : CampaignSessions()) {
            if (s.date != dnd::todayDate() && s.title != dnd::todayDate()) continue;
            const std::string path = vaultStore().index().absolutePath(s.path);
            const auto text = dnd::readFile(path);
            if (!text) break;
            const std::time_t now = std::time(nullptr);
            std::tm local{}, utc{};
#ifdef _WIN32
            localtime_s(&local, &now);
            gmtime_s(&utc, &now);
#else
            localtime_r(&now, &local);
            gmtime_r(&now, &utc);
#endif
            utc.tm_isdst = local.tm_isdst;
            const int offset = static_cast<int>(std::difftime(std::mktime(&local), std::mktime(&utc)) / 60);
            std::vector<std::string> lines;
            lines.reserve(fresh.size());
            for (std::size_t i : fresh) lines.push_back(dnd::whisperNoteLine(c.whispers.list[i], offset));
            if (dnd::writeFileAtomic(path, dnd::addWhisperLines(*text, lines), nullptr)) {
                for (std::size_t i : fresh) c.whispers.list[i].inNote = true;
                vaultStore().refreshSoon();
            }
            break;
        }
    }
    std::string error;
    if (c.campaign->saveWhispers(c.whispers, &error)) return true;
    Toast("Couldn't save the whispers: " + error, ToastKind::Error);
    return false;
}

bool AddLootToLog(const std::string& title, const std::vector<std::string>& lines) {
    CampaignStore& store = campaigns();
    if (!store.active()) return false;
    std::string error;
    if (!store.campaign->appendLoot(dnd::todayDate(), title, lines, &error)) {
        Toast("Couldn't update the loot log: " + error, ToastKind::Error);
        return false;
    }
    store.lootLog = store.campaign->loadLootLog();
    Toast("Added to the " + store.campaign->name() + " loot log", ToastKind::Success);
    return true;
}

// ---- Session notes ----------------------------------------------------------------------

namespace {
struct PendingAppend {
    bool open = false;
    std::string title;
    std::vector<std::string> lines;
};
PendingAppend& pending() {
    static PendingAppend p;
    return p;
}

bool appendToNote(const std::string& relativePath, const std::string& title, const std::vector<std::string>& lines) {
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string path = vault.absolutePath(relativePath);
    const auto text = dnd::readFile(path);
    std::string error;
    if (!text || !dnd::writeFileAtomic(path, dnd::appendToToolboxSection(*text, title, lines), &error)) {
        Toast("Couldn't update " + relativePath + (error.empty() ? "" : ": " + error), ToastKind::Error);
        return false;
    }
    vaultStore().refreshSoon();
    Toast("Added to " + relativePath, ToastKind::Success);
    return true;
}
} // namespace

std::vector<dnd::SessionNote> CampaignSessions() {
    const CampaignStore& store = campaigns();
    if (!store.active() || store.sessionGroup.empty() || !vaultStore().ready()) return {};
    return dnd::listSessions(vaultStore().index(), store.sessionGroup);
}

std::string SuggestSessionGroup() {
    const CampaignStore& store = campaigns();
    if (!vaultStore().ready()) return "";
    std::string initials;
    if (store.active()) {
        std::istringstream words(store.campaign->name());
        std::string w;
        while (words >> w)
            if (!dnd::equalsIgnoreCase(w, "the") && !dnd::equalsIgnoreCase(w, "a") && !dnd::equalsIgnoreCase(w, "an"))
                initials += static_cast<char>(std::toupper(static_cast<unsigned char>(w[0])));
    }
    if (!initials.empty() && !dnd::listSessions(vaultStore().index(), initials).empty()) return initials;
    return initials.empty() ? dnd::guessSessionGroup(vaultStore().index()) : initials;
}

bool SetSessionGroup(const std::string& group) {
    CampaignStore& store = campaigns();
    if (!store.active()) return false;
    std::string error;
    if (!store.campaign->setSessionGroup(dnd::trim(group), &error)) {
        Toast("Couldn't save the session group: " + error, ToastKind::Error);
        return false;
    }
    store.sessionGroup = dnd::trim(group);
    vaultStore().refreshSoon();
    return true;
}

std::string LayoutFolder(const std::string& kind, const std::string& at) {
    const CampaignStore& store = campaigns();
    if (vaultStore().ready())
        if (const auto place = CurrentFolderLayout().placeForNew(
                kind == "monster" ? "creature" : kind, "", at.empty() ? nullptr : vaultStore().index().resolve(at)))
            return place->folder;
    if (kind == "city-map") return LayoutFolder("map");
    if (store.active())
        if (std::string custom = dnd::trim(store.campaign->property("folder-" + kind)); !custom.empty()) {
            while (!custom.empty() && custom.back() == '/') custom.pop_back();
            return custom;
        }
    if (!vaultStore().ready()) return "";
    const dnd::VaultIndex& vault = vaultStore().index();
    if (kind == "session") // the campaign's own Sessions folder, never a root one (#466)
        return dnd::sessionFolderFor(vault, store.active() ? store.campaign->folder() : std::string());
    // Player characters belong to the campaign: its "PCs" folder.
    if (kind == "pc") return store.active() ? store.campaign->folder() + "/PCs" : "PCs";
    // NPCs, shops, items and monsters are shared world material: never a campaign folder.
    const std::string world = CurrentWorldFolder();
    auto inCampaign = [&store](const std::string& folder) {
        return !dnd::campaignFolderOf(folder + "/x.md", store.campaignFolders).empty();
    };
    if (std::string learned = dnd::homeFolderFor(vault, kind, world, {}, CurrentWorldScope());
        !learned.empty() && !inCampaign(learned))
        return learned;
    const std::string base = world.empty() ? "" : world + "/";
    if (kind == "npc") return base + "Characters/NPCs";
    if (kind == "monster") return base + "World Lore/Creatures";
    if (kind == "shop") return base + "World Lore/Shops";
    if (kind == "item") return base + "World Lore/Items";
    if (kind == "table") return base + "Tables";
    if (kind == "generated") return base + "Generated";
    if (kind == "route") return base + "Routes";
    if (kind == "map") return base + "Maps";
    if (kind == "slab") return base + "Slabs";
    if (const auto* type = dnd::layoutType(kind)) // nothing of its type yet
        return base + (std::string(type->shown).find('<') == std::string::npos ? type->shown : "Places");
    return base + "Reference"; // rules, spells, conditions... saved from the Reference page
}

std::string CreateTodaySession() {
    const CampaignStore& store = campaigns();
    if (!store.active() || store.sessionGroup.empty() || !vaultStore().ready()) return "";
    std::string error;
    const auto created = dnd::createSessionNote(vaultStore().index(), dnd::todayDate(), store.sessionGroup, &error,
                                                LayoutFolder("session"));
    if (!created) {
        Toast("Couldn't create the session note: " + error, ToastKind::Error);
        return "";
    }
    StampNewSessionNote(created->note.path);
    vaultStore().refreshSoon();
    Toast("Created session " + std::to_string(created->note.number) + " (" + created->note.path + ")",
          ToastKind::Success);
    return created->note.path;
}

void AppendToSession(const std::string& title, const std::vector<std::string>& lines) {
    const CampaignStore& store = campaigns();
    if (!store.active()) return;
    if (store.sessionGroup.empty()) {
        Toast("Set the campaign's session group on the Campaign page first", ToastKind::Warning);
        return;
    }
    for (const auto& s : CampaignSessions())
        if (s.date == dnd::todayDate() || s.title == dnd::todayDate()) {
            appendToNote(s.path, title, lines);
            return;
        }
    pending() = {true, title, lines};
}

void DrawSessionAppendDialog() {
    PendingAppend& p = pending();
    if (p.open) {
        ImGui::OpenPopup("Add to a session note");
        p.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Add to a session note", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    ImGui::TextUnformatted(("There's no session note for today (" + dnd::todayDate() + ").").c_str());
    ImGui::Spacing();
    if (ui::PrimaryButton("Create today's session note")) {
        const std::string path = CreateTodaySession();
        if (!path.empty()) {
            // The index hasn't seen the new file yet; append directly.
            const std::string full = vaultStore().index().absolutePath(path);
            if (const auto text = dnd::readFile(full))
                dnd::writeFileAtomic(full, dnd::appendToToolboxSection(*text, p.title, p.lines), nullptr);
            vaultStore().refreshSoon();
        }
        ImGui::CloseCurrentPopup();
    }
    const auto sessions = CampaignSessions();
    if (!sessions.empty()) {
        ImGui::Spacing();
        ui::SectionLabel("Or add it to a recent session");
        const std::size_t shown = std::min<std::size_t>(sessions.size(), 5);
        for (std::size_t i = 0; i < shown; ++i) {
            const auto& s = sessions[sessions.size() - 1 - i];
            const std::string label = "Session " + std::to_string(s.number) + " - " + s.date + "##" + s.path;
            if (ui::Selectable(label.c_str())) {
                appendToNote(s.path, p.title, p.lines);
                ImGui::CloseCurrentPopup();
            }
        }
    }
    ImGui::Spacing();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

std::vector<std::string> CombatSummaryLines() {
    const dnd::Encounter& e = CurrentEncounter();
    std::vector<std::string> lines;
    std::string who, defeated;
    for (const auto& c : e.combatants()) {
        if (c.isLair) continue;
        who += (who.empty() ? "" : ", ") + c.name;
        if (c.isDefeated()) defeated += (defeated.empty() ? "" : ", ") + c.name;
    }
    if (e.round() > 0) lines.push_back("- Rounds: " + std::to_string(e.round()));
    const auto summary = dnd::summarizeCombat(e, static_cast<int>(campaigns().party.size()));
    if (summary.xpTotal > 0)
        lines.push_back("- XP: " + std::to_string(summary.xpTotal) +
                        (summary.pcs > 0 ? " (" + std::to_string(summary.xpEach) + " each for " +
                                               std::to_string(summary.pcs) + " characters)"
                                         : ""));
    lines.push_back("- Combatants: " + (who.empty() ? std::string("none") : who));
    lines.push_back("- Defeated: " + (defeated.empty() ? std::string("none") : defeated));
    for (const auto& c : e.combatants()) {
        if (!c.isPlayer) continue;
        std::string conditions;
        for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i)
            if (c.hasCondition(i))
                conditions += (conditions.empty() ? "" : ", ") + std::string(dnd::kConditionNames[i]);
        lines.push_back("- " + c.name + ": " + std::to_string(c.hp) + "/" + std::to_string(c.maxHp) + " HP" +
                        (conditions.empty() ? "" : " (" + conditions + ")"));
    }
    const CampaignStore& store = campaigns();
    for (const auto& entry : store.lootLog)
        if (entry.heading.rfind(dnd::todayDate(), 0) == 0) {
            lines.push_back("- Loot: " +
                            entry.heading.substr(std::min(entry.heading.size(), dnd::todayDate().size() + 3)));
            for (const auto& l : entry.lines) lines.push_back("    - " + l);
        }
    return lines;
}

} // namespace MyApp
