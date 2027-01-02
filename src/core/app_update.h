#pragma once

// Checking GitHub for a newer DnD Toolbox release and swapping the downloaded build in.

#include <optional>
#include <string>

namespace dnd {

inline constexpr const char* kAppRepo = "MrPTowers/dnd-app";

struct AppRelease {
    std::string version;   // "0.24.1" (the tag without "v")
    std::string pageUrl;   // the release page on GitHub
    std::string assetName; // the download for this platform ("" when the release has none)
    std::string assetUrl;
    long long assetSize = 0; // bytes
};

// GitHub's API address for the newest release.
std::string latestReleaseApiUrl();
// CHANGELOG.md as it was at a release's tag.
std::string releaseChangelogUrl(const std::string& version);
// The end of this platform's download name: "-windows-portable.zip" or "-x86_64.AppImage".
std::string releaseAssetSuffix();
// The newest release from GitHub's JSON, picking the asset whose name ends with `assetSuffix`.
std::optional<AppRelease> parseLatestRelease(const std::string& json, const std::string& assetSuffix);
// GitHub's API address for the recent releases, pre-releases included (#460).
std::string releasesApiUrl();
// The newest release in GitHub's list (by version, drafts left out), and pre-releases (release candidates) only
// when `testBuilds` is on (Settings > About > Test builds).
std::optional<AppRelease> parseNewestRelease(const std::string& json, const std::string& assetSuffix, bool testBuilds);
// True for a pre-release version ("1.0.0-rc.1").
bool isTestBuild(const std::string& version);
bool isDevelopmentBuild(const std::string& version); // "2.0.0-dev": built on someone's own computer (#561)

// The Windows setup (#411/#412): its uninstall key under HKEY_CURRENT_USER (Inno Setup's "<AppId>_is1"), where
// Windows' Installed apps list reads the version.
inline constexpr const char* kUninstallKey =
    "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{6C1B9E52-3F0A-4C7E-9B7D-2A4F5E8D1C33}_is1";
// True when the program folder is a copy installed by the setup (it holds the setup's uninstaller).
bool isInstalledCopy(const std::string& programDir);

// True once a day has passed since the last check (or there was none).
bool updateCheckDue(long long lastCheck, long long now);

// Unpacks a zip into `dir`. Returns "" on success, otherwise an error message.
std::string extractZip(const std::string& zipPath, const std::string& dir);

// Moves every file under `newRoot` into `installDir`. A file that's already there (even a running
// program) is first renamed to "<name>.old-update" and listed in `oldListPath`, so it can be
// deleted on the next start; if a move fails, everything is put back. Returns "" on success.
std::string installUpdateFiles(const std::string& newRoot, const std::string& installDir,
                               const std::string& oldListPath);
// Deletes the files listed by installUpdateFiles (and the list) once the new build runs.
void removeOldUpdateFiles(const std::string& oldListPath);

} // namespace dnd
