#pragma once

#include "core/config.h"

#include <string>

namespace dnd {

// User preferences. Defaults come from assets/config/app.conf and are overridden by
// settings.conf in the per-user config directory, which is the only file the app writes.
struct Settings {
    std::string theme = "charcoal"; // a theme id from core/themes.h (#424): "theme_id"; old files have "theme" 0/1/2
    float fontScale = 1.0f;         // the zoom (#406): 0.8 .. 1.5 of everything, on top of DPI scaling ("font_scale")
    bool animations = true;
    bool colorblind = false; // the colorblind-safe palette on top of the theme (#410)
    bool viewports = true;   // allow tools to be dragged out as OS windows
    bool sidebarCollapsed = false;
    bool mapLayers = true; // and its layers beside it (#546)
    bool mapKeys = true;   // the map maker shows its keys under the map (#543)
    // The map maker's last used ones and favorites, by key (recents.h, #544, #545).
    std::string groundRecent = "forest|hills|rock", groundFavorites;
    std::string stampRecent = "mountain|roundtree|village", stampFavorites;
    std::string buildingRecent = "citytownhouse|citycottage|cityinn", buildingFavorites;
    std::string lightRecent, lightFavorites;
    bool allWorlds = false; // lists show every world of the vault, not only the open campaign's (#528)

    int windowX = -1, windowY = -1; // -1 = let the OS decide
    int windowWidth = 1280, windowHeight = 800;
    bool maximized = false;
    bool startMaximized = true; // open maximized every launch (otherwise restore the last size)
    int frameStyle = 0;         // window frame: 0 = automatic, 1 = app-drawn (themed), 2 = system

    std::string spellList = "data/list.txt";  // seed for the first spell list (relative to assets/)
    std::string currentSpellList = "Default"; // selected list in <userConfigDir>/spell-lists
    std::string fivetoolsDir;                 // "" = automatic: the in-app download, else assets/5etools/data
    int rulesEdition = 2014;                  // 2014 or 2024 D&D rules (monsters, encounter difficulty)
    std::string vaultPath;                    // Obsidian vault folder ("" = not connected)
    std::string campaignFolder;               // open campaign, relative to the vault ("" = none)
    // Home's pinned tiles in order (page ids, comma-separated); "" = the defaults.
    std::string homeTiles;
    // Campaign page: the party members whose spell slots & resources are folded ("|"-separated names;
    // "*" folds the whole section).
    std::string foldedResources;
    std::string quickToolsTab = "dice";                    // last tab on the Quick Tools page (a page id)
    int shopKind = 0, shopSettlement = 1, shopEdition = 2; // last Shops page choices
    std::string shopOptions;                               // Shops "More options" (serializeShopOptions)
    std::string shortcuts;                                 // rebound keyboard shortcuts (serializeShortcutOverrides)
    float ambienceVolume = 0.8f;                           // local ambience master volume, 0..1 (#338)
    float stingerVolume = 0.8f;    // the stingers' volume (one-shots from Audio/Stingers), 0..1 (#477)
    std::string musicBotCommand;   // Discord music bot command copied before a track's link, e.g. "/play" (#473)
    int rollTarget = 0;            // where dice rolls go: 0 the app, 1 TaleSpire (dice links)
    std::string travelSpeeds;      // map route mph per travel mode (serializeTravelSpeeds; "" = rules)
    std::string lastSeenVersion;   // app version whose changes were last shown ("What's new")
    std::string setup;             // the first-start setup (#228): "" = never seen, "open", "later" or "done"
    bool sharedPages = false;      // the player pages were shared on the network once (the setup's last step)
    bool autoUpdateCheck = true;   // look for a new release once a day
    bool testBuilds = false;       // also offer release candidates (GitHub pre-releases, #460)
    bool shareDmRolls = true;      // the DM's (non-hidden) rolls show in the players' roll feed
    long long lastUpdateCheck = 0; // unix seconds of the last automatic check
    std::string symbioteToken;     // pairing code for the TaleSpire Symbiote ("" = made on first use)
    // Player pages in the cloud (a Cloudflare Worker on the DM's account; see cloud_sync.h):
    std::string cloudToken;     // Cloudflare API token ("" = not set up)
    std::string cloudAccount;   // Cloudflare account id
    std::string cloudUrl;       // the Worker's address, "https://dnd-toolbox.<sub>.workers.dev/" ("" = not set up)
    std::string cloudSyncKey;   // the secret the app sends to the Worker
    std::string cloudCampaigns; // JSON: campaign folder -> {"key": ..., "code": ...}
    bool cloudPaused = false;   // set up, but not syncing

    std::string backupDir;    // backups (#227): "" = "backups" in the settings folder
    int backupLimitMb = 1024; // the most they may take (0 = no limit)

    void readFrom(const Config& cfg);
    void writeTo(Config& cfg) const;
    void clamp();
};

Settings loadSettings(const std::string& defaultsPath, const std::string& userPath);
bool saveSettings(const Settings& settings, const std::string& userPath);

// Convenience wrappers using assets/config/app.conf and <userConfigDir>/settings.conf.
Settings loadSettings();
bool saveSettings(const Settings& settings);

// The zoom steps Ctrl + / Ctrl - go through (#406): 80, 90, 100, 110, 125, 150%. The next one up (direction 1) or
// down (-1) from `zoom` (which may sit between steps); the same at either end.
float zoomStep(float zoom, int direction);

} // namespace dnd
