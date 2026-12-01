#pragma once

#include "core/data_update.h"
#include "core/fivetools.h"

#include <string>
#include <vector>

namespace MyApp {

// 5etools data shared by every tool window (loot generator, spell import, ...).
struct FiveToolsStore {
    std::string dataDir; // as entered by the user; relative paths resolve under assets/ ("" = automatic)
    bool attempted = false;
    dnd::FiveToolsData data;
    std::string status;
    int generation = 0; // bumped on every load so windows can refresh cached views

    bool hasLoot() const { return data.loot.has_value(); }
    bool hasItems() const { return data.items.has_value(); }
    bool hasSpells() const { return !data.spells.empty(); }

    // True when the folder is automatic: the in-app download if there is one, else assets/5etools/data.
    bool automatic() const { return dataDir.empty() || dataDir == "5etools/data"; }
    // The folder the data is read from.
    std::string path() const;

    // (Re)loads the data from dataDir and remembers the path in app.conf.
    void load();
    // Loads once, the first time any window needs the data.
    void ensureLoaded() {
        if (!attempted) load();
    }
};

FiveToolsStore& fiveTools();

// The in-app download of the 5etools data: <user config dir>/5etools/data.
std::string DownloadedDataDir();
bool HasDownloadedData();
dnd::DataUpdater& dataUpdater();
// Starts a download / update check (`manual`: report "up to date" and errors with a toast).
void StartDataUpdate(bool manual);
// Each frame: the weekly background check after start, and reloading when an update finishes.
void DataUpdateTick();

// Homebrew (homebrew_settings.cpp).
std::vector<std::string> EnabledHomebrewTexts();          // the enabled homebrew files' JSON
void AppendVaultMonsters(std::vector<dnd::Monster>& out); // replaces the vault statblock monsters
void ApplyHomebrewSources();                              // registry for the homebrew marks
void HomebrewTick();                                      // downloads, weekly update, vault changes
void ShowHomebrewBrowser(const std::string& query = "");  // opens the browser (Settings page)

} // namespace MyApp
