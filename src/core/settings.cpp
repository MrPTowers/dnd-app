#include "core/settings.h"
#include "core/themes.h"

#include "core/user_paths.h"

#include <algorithm>
#include <string>

namespace dnd {

namespace {
int toInt(const std::string& s, int fallback) {
    try {
        return s.empty() ? fallback : std::stoi(s);
    } catch (...) {
        return fallback;
    }
}

float toFloat(const std::string& s, float fallback) {
    try {
        return s.empty() ? fallback : std::stof(s);
    } catch (...) {
        return fallback;
    }
}

bool toBool(const std::string& s, bool fallback) {
    if (s == "1" || s == "true" || s == "yes" || s == "on") return true;
    if (s == "0" || s == "false" || s == "no" || s == "off") return false;
    return fallback;
}
} // namespace

void Settings::readFrom(const Config& cfg) {
    if (const std::string id = cfg.get("theme_id"); !id.empty())
        theme = id;
    else if (const std::string old = cfg.get("theme"); !old.empty()) // before #424: 0 dark, 1 light, 2 high contrast
        theme = old == "1" ? "light" : old == "2" ? kHighContrastTheme : kDefaultTheme;
    fontScale = toFloat(cfg.get("font_scale"), fontScale);
    ambienceVolume = toFloat(cfg.get("ambience_volume"), ambienceVolume);
    stingerVolume = toFloat(cfg.get("stinger_volume"), stingerVolume);
    animations = toBool(cfg.get("animations"), animations);
    colorblind = toBool(cfg.get("colorblind"), colorblind);
    viewports = toBool(cfg.get("viewports"), viewports);
    sidebarCollapsed = toBool(cfg.get("sidebar_collapsed"), sidebarCollapsed);
    mapKeys = toBool(cfg.get("map_keys"), mapKeys);
    mapLayers = toBool(cfg.get("map_layers"), mapLayers);
    groundRecent = cfg.get("ground_recent", groundRecent);
    groundFavorites = cfg.get("ground_favorites", groundFavorites);
    stampRecent = cfg.get("stamp_recent", stampRecent);
    stampFavorites = cfg.get("stamp_favorites", stampFavorites);
    buildingRecent = cfg.get("building_recent", buildingRecent);
    buildingFavorites = cfg.get("building_favorites", buildingFavorites);
    lightRecent = cfg.get("light_recent", lightRecent);
    lightFavorites = cfg.get("light_favorites", lightFavorites);
    allWorlds = toBool(cfg.get("all_worlds"), allWorlds);
    windowX = toInt(cfg.get("window_x"), windowX);
    windowY = toInt(cfg.get("window_y"), windowY);
    windowWidth = toInt(cfg.get("window_width"), windowWidth);
    windowHeight = toInt(cfg.get("window_height"), windowHeight);
    maximized = toBool(cfg.get("maximized"), maximized);
    startMaximized = toBool(cfg.get("start_maximized"), startMaximized);
    frameStyle = toInt(cfg.get("frame_style"), frameStyle);
    rulesEdition = toInt(cfg.get("rules_edition"), rulesEdition);
    spellList = cfg.get("spell_list", spellList);
    currentSpellList = cfg.get("current_spell_list", currentSpellList);
    fivetoolsDir = cfg.get("fivetools_data_dir", fivetoolsDir);
    vaultPath = cfg.get("vault_path", vaultPath);
    musicBotCommand = cfg.get("music_bot_command", musicBotCommand);
    campaignFolder = cfg.get("campaign_folder", campaignFolder);
    lastSeenVersion = cfg.get("last_seen_version", lastSeenVersion);
    setup = cfg.get("setup", setup);
    sharedPages = cfg.get("shared_pages", sharedPages ? "1" : "0") == "1";
    symbioteToken = cfg.get("symbiote_token", symbioteToken);
    backupDir = cfg.get("backup_dir", backupDir);
    backupLimitMb = toInt(cfg.get("backup_limit_mb"), backupLimitMb);
    cloudToken = cfg.get("cloud_token", cloudToken);
    cloudAccount = cfg.get("cloud_account", cloudAccount);
    cloudUrl = cfg.get("cloud_url", cloudUrl);
    cloudSyncKey = cfg.get("cloud_sync_key", cloudSyncKey);
    cloudCampaigns = cfg.get("cloud_campaigns", cloudCampaigns);
    cloudPaused = toBool(cfg.get("cloud_paused"), cloudPaused);
    autoUpdateCheck = toBool(cfg.get("auto_update_check"), autoUpdateCheck);
    testBuilds = toBool(cfg.get("test_builds"), testBuilds);
    shareDmRolls = toBool(cfg.get("share_dm_rolls"), shareDmRolls);
    try {
        lastUpdateCheck = std::stoll(cfg.get("last_update_check", "0"));
    } catch (...) {
        lastUpdateCheck = 0;
    }
    quickToolsTab = cfg.get("quick_tools_tab", quickToolsTab);
    homeTiles = cfg.get("home_tiles", homeTiles);
    foldedResources = cfg.get("folded_resources", foldedResources);
    shopKind = toInt(cfg.get("shop_kind"), shopKind);
    shopSettlement = toInt(cfg.get("shop_settlement"), shopSettlement);
    shopEdition = toInt(cfg.get("shop_edition"), shopEdition);
    shopOptions = cfg.get("shop_options", shopOptions);
    travelSpeeds = cfg.get("travel_speeds", travelSpeeds);
    shortcuts = cfg.get("shortcuts", shortcuts);
    rollTarget = toInt(cfg.get("roll_target"), rollTarget) == 1 ? 1 : 0;
    clamp();
}

void Settings::writeTo(Config& cfg) const {
    cfg.set("theme_id", theme);
    cfg.set("font_scale", std::to_string(fontScale));
    cfg.set("ambience_volume", std::to_string(ambienceVolume));
    cfg.set("stinger_volume", std::to_string(stingerVolume));
    cfg.set("animations", animations ? "1" : "0");
    cfg.set("colorblind", colorblind ? "1" : "0");
    cfg.set("viewports", viewports ? "1" : "0");
    cfg.set("sidebar_collapsed", sidebarCollapsed ? "1" : "0");
    cfg.set("map_keys", mapKeys ? "1" : "0");
    cfg.set("map_layers", mapLayers ? "1" : "0");
    cfg.set("ground_recent", groundRecent);
    cfg.set("ground_favorites", groundFavorites);
    cfg.set("stamp_recent", stampRecent);
    cfg.set("stamp_favorites", stampFavorites);
    cfg.set("building_recent", buildingRecent);
    cfg.set("building_favorites", buildingFavorites);
    cfg.set("light_recent", lightRecent);
    cfg.set("light_favorites", lightFavorites);
    cfg.set("all_worlds", allWorlds ? "1" : "0");
    cfg.set("window_x", std::to_string(windowX));
    cfg.set("window_y", std::to_string(windowY));
    cfg.set("window_width", std::to_string(windowWidth));
    cfg.set("window_height", std::to_string(windowHeight));
    cfg.set("maximized", maximized ? "1" : "0");
    cfg.set("start_maximized", startMaximized ? "1" : "0");
    cfg.set("frame_style", std::to_string(frameStyle));
    cfg.set("rules_edition", std::to_string(rulesEdition));
    cfg.set("spell_list", spellList);
    cfg.set("current_spell_list", currentSpellList);
    cfg.set("fivetools_data_dir", fivetoolsDir);
    cfg.set("vault_path", vaultPath);
    cfg.set("music_bot_command", musicBotCommand);
    cfg.set("campaign_folder", campaignFolder);
    cfg.set("last_seen_version", lastSeenVersion);
    cfg.set("setup", setup);
    cfg.set("shared_pages", sharedPages ? "1" : "0");
    cfg.set("symbiote_token", symbioteToken);
    cfg.set("backup_dir", backupDir);
    cfg.set("backup_limit_mb", std::to_string(backupLimitMb));
    cfg.set("cloud_token", cloudToken);
    cfg.set("cloud_account", cloudAccount);
    cfg.set("cloud_url", cloudUrl);
    cfg.set("cloud_sync_key", cloudSyncKey);
    cfg.set("cloud_campaigns", cloudCampaigns);
    cfg.set("cloud_paused", cloudPaused ? "true" : "false");
    cfg.set("auto_update_check", autoUpdateCheck ? "true" : "false");
    cfg.set("test_builds", testBuilds ? "true" : "false");
    cfg.set("share_dm_rolls", shareDmRolls ? "true" : "false");
    cfg.set("last_update_check", std::to_string(lastUpdateCheck));
    cfg.set("quick_tools_tab", quickToolsTab);
    cfg.set("home_tiles", homeTiles);
    cfg.set("folded_resources", foldedResources);
    cfg.set("shop_kind", std::to_string(shopKind));
    cfg.set("shop_settlement", std::to_string(shopSettlement));
    cfg.set("shop_edition", std::to_string(shopEdition));
    cfg.set("shop_options", shopOptions);
    cfg.set("travel_speeds", travelSpeeds);
    cfg.set("roll_target", std::to_string(rollTarget));
    cfg.set("shortcuts", shortcuts);
}

void Settings::clamp() {
    if (!findTheme(theme)) theme = kDefaultTheme;
    fontScale = std::clamp(fontScale, 0.8f, 1.5f);
    ambienceVolume = std::clamp(ambienceVolume, 0.0f, 1.0f);
    stingerVolume = std::clamp(stingerVolume, 0.0f, 1.0f);
    frameStyle = std::clamp(frameStyle, 0, 2);
    if (rulesEdition != 2024) rulesEdition = 2014;
    windowWidth = std::clamp(windowWidth, 800, 10000);
    windowHeight = std::clamp(windowHeight, 500, 10000);
    backupLimitMb = std::clamp(backupLimitMb, 0, 1024 * 1024);
    shopKind = std::clamp(shopKind, 0, 6);
    shopSettlement = std::clamp(shopSettlement, 0, 3);
    shopEdition = std::clamp(shopEdition, 0, 2);
}

Settings loadSettings(const std::string& defaultsPath, const std::string& userPath) {
    Settings settings;
    Config defaults;
    if (defaults.load(defaultsPath)) settings.readFrom(defaults);
    Config user;
    if (user.load(userPath)) settings.readFrom(user);
    return settings;
}

bool saveSettings(const Settings& settings, const std::string& userPath) {
    Config cfg;
    settings.writeTo(cfg);
    return cfg.save(userPath);
}

Settings loadSettings() { return loadSettings(configPath(), userFile("settings.conf")); }

bool saveSettings(const Settings& settings) { return saveSettings(settings, userFile("settings.conf")); }

float zoomStep(float zoom, int direction) {
    static const float steps[] = {0.8f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f};
    if (direction > 0) {
        for (float s : steps)
            if (s > zoom + 0.001f) return s;
        return steps[5];
    }
    if (direction < 0) {
        for (int i = 5; i >= 0; --i)
            if (steps[i] < zoom - 0.001f) return steps[i];
        return steps[0];
    }
    return zoom;
}

} // namespace dnd
