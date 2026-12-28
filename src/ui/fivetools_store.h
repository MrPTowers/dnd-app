#pragma once

#include "core/data_update.h"
#include "core/fivetools.h"

#include <atomic>
#include <memory>
#include <mutex>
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

    // (Re)loads the data from dataDir in the background and remembers the path in app.conf.
    // `announce`: show a toast with the result when it finishes.
    void load(bool announce = false);
    // Starts loading once, the first time any window needs the data (returns right away).
    void ensureLoaded() {
        if (!attempted) load();
    }
    // For actions that need the data now (generate loot, stock a shop): loads and waits.
    void ensureReady();
    bool loading() const { return job != nullptr; }
    int progress() const; // 0-100 while loading
    std::string step() const;
    // Each frame: moves a finished background load in.
    void tick();

    struct Job {
        std::atomic<bool> done{false};
        std::atomic<int> percent{0};
        mutable std::mutex mutex;
        std::string step; // guarded by mutex
        dnd::FiveToolsData data;
    };
    std::shared_ptr<Job> job; // the load in progress (nullptr = none)
    bool announce = false;    // toast the result when the load finishes
    bool reloadAfter = false; // load() was called during a load: load again with the new folder/homebrew

private:
    void apply();
};

FiveToolsStore& fiveTools();

// The in-app download of the 5etools data: <user config dir>/5etools/data.
std::string DownloadedDataDir();
bool HasDownloadedData();
dnd::DataUpdater& dataUpdater();
// Starts a download / update check (`manual`: report "up to date" and errors with a toast).
void StartDataUpdate(bool manual);
void DrawDataDownload(); // its button, or its progress
// Each frame: the weekly background check after start, and reloading when an update finishes.
void DataUpdateTick();

// Homebrew (homebrew_settings.cpp).
std::vector<std::string> EnabledHomebrewTexts();          // the enabled homebrew files' JSON
void AppendVaultMonsters(std::vector<dnd::Monster>& out); // replaces the vault statblock monsters
void ApplyHomebrewSources();                              // registry for the homebrew marks
void HomebrewTick();                                      // downloads, weekly update, vault changes
void ShowHomebrewBrowser(const std::string& query = "");  // opens the browser (Settings page)

} // namespace MyApp
