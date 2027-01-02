#include "core/app_update.h"

#include "core/changelog.h"

#include "core/process.h"
#include "core/storage.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace dnd {

namespace fs = std::filesystem;

std::string latestReleaseApiUrl() {
    return std::string("https://api.github.com/repos/") + kAppRepo + "/releases/latest";
}

std::string releaseChangelogUrl(const std::string& version) {
    return std::string("https://raw.githubusercontent.com/") + kAppRepo + "/v" + version + "/CHANGELOG.md";
}

std::string releaseAssetSuffix() {
#ifdef _WIN32
    return "-windows-portable.zip";
#else
    return "-x86_64.AppImage";
#endif
}

namespace {
std::optional<AppRelease> releaseFrom(const nlohmann::json& doc, const std::string& assetSuffix, bool testBuilds) {
    if (!doc.is_object() || !doc.contains("tag_name") || !doc["tag_name"].is_string()) return std::nullopt;
    if (doc.value("draft", false) || (doc.value("prerelease", false) && !testBuilds)) return std::nullopt;
    AppRelease r;
    r.version = doc["tag_name"].get<std::string>();
    if (!r.version.empty() && (r.version[0] == 'v' || r.version[0] == 'V')) r.version.erase(0, 1);
    if (r.version.empty()) return std::nullopt;
    r.pageUrl = doc.value("html_url", std::string());
    if (doc.contains("assets") && doc["assets"].is_array()) {
        for (const auto& a : doc["assets"]) {
            if (!a.is_object()) continue;
            const std::string name = a.value("name", std::string());
            if (name.size() < assetSuffix.size() ||
                name.compare(name.size() - assetSuffix.size(), assetSuffix.size(), assetSuffix) != 0)
                continue;
            r.assetName = name;
            r.assetUrl = a.value("browser_download_url", std::string());
            r.assetSize = a.value("size", 0LL);
            break;
        }
    }
    if (isTestBuild(r.version) && !testBuilds) return std::nullopt;
    return r;
}
} // namespace

std::optional<AppRelease> parseLatestRelease(const std::string& json, const std::string& assetSuffix) {
    return releaseFrom(nlohmann::json::parse(json, nullptr, false), assetSuffix, false);
}

std::string releasesApiUrl() {
    return std::string("https://api.github.com/repos/") + kAppRepo + "/releases?per_page=30";
}

bool isDevelopmentBuild(const std::string& version) {
    const std::string end = "-dev";
    return version.size() > end.size() && version.compare(version.size() - end.size(), end.size(), end) == 0;
}

bool isTestBuild(const std::string& version) {
    return version.find('-') != std::string::npos && !isDevelopmentBuild(version);
}

std::optional<AppRelease> parseNewestRelease(const std::string& json, const std::string& assetSuffix, bool testBuilds) {
    const auto doc = nlohmann::json::parse(json, nullptr, false);
    if (!doc.is_array()) return std::nullopt;
    std::optional<AppRelease> best;
    for (const auto& item : doc)
        if (auto r = releaseFrom(item, assetSuffix, testBuilds);
            r && (!best || compareVersions(r->version, best->version) > 0))
            best = std::move(r);
    return best;
}

bool isInstalledCopy(const std::string& programDir) {
    std::error_code ec;
    return !programDir.empty() && std::filesystem::exists(std::filesystem::u8path(programDir) / "unins000.exe", ec);
}

bool updateCheckDue(long long lastCheck, long long now) { return lastCheck <= 0 || now - lastCheck >= 24 * 60 * 60; }

std::string extractZip(const std::string& zipPath, const std::string& dir) {
    std::error_code ec;
    fs::remove_all(fs::u8path(dir), ec);
    fs::create_directories(fs::u8path(dir), ec);
#ifdef _WIN32
    // Windows 10 and 11 ship bsdtar, which reads zips; PowerShell is the fallback.
    std::string tar = "tar";
    if (const char* root = std::getenv("SystemRoot")) tar = std::string(root) + "\\System32\\tar.exe";
    if (runProcess({tar, "-xf", zipPath, "-C", dir}) == 0) return "";
    if (runProcess({"powershell", "-NoProfile", "-NonInteractive", "-Command",
                    "Expand-Archive -LiteralPath '" + zipPath + "' -DestinationPath '" + dir + "' -Force"}) == 0)
        return "";
#else
    if (runProcess({"unzip", "-q", "-o", zipPath, "-d", dir}) == 0) return "";
    if (runProcess({"bsdtar", "-xf", zipPath, "-C", dir}) == 0) return "";
#endif
    return "couldn't unpack the download";
}

namespace {
// Rename, or copy and delete when the folders are on different drives.
bool moveFile(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::rename(from, to, ec);
    if (!ec) return true;
    ec.clear();
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) return false;
    fs::remove(from, ec);
    return true;
}
} // namespace

std::string installUpdateFiles(const std::string& newRoot, const std::string& installDir,
                               const std::string& oldListPath) {
    const fs::path source = fs::u8path(newRoot), target = fs::u8path(installDir);
    std::error_code ec;
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(source, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec))
        if (it->is_regular_file(ec)) files.push_back(fs::relative(it->path(), source, ec));
    if (ec || files.empty()) return "the download has no files";

    std::vector<std::pair<fs::path, fs::path>> renamed; // installed file -> its .old-update copy
    std::vector<fs::path> added;                        // new files that weren't there before
    const auto rollBack = [&] {
        std::error_code e;
        for (const auto& f : added) fs::remove(f, e);
        for (const auto& [file, old] : renamed) {
            fs::remove(file, e);
            fs::rename(old, file, e);
        }
    };
    for (const auto& rel : files) {
        const fs::path dest = target / rel;
        fs::create_directories(dest.parent_path(), ec);
        if (fs::exists(dest, ec)) {
            fs::path old = dest;
            old += ".old-update";
            fs::remove(old, ec); // a leftover from an earlier update
            fs::rename(dest, old, ec);
            if (ec) {
                rollBack();
                return "couldn't replace " + dest.u8string() + " (" + ec.message() + ")";
            }
            renamed.emplace_back(dest, old);
        }
        if (!moveFile(source / rel, dest)) {
            rollBack();
            return "couldn't write " + dest.u8string();
        }
        added.push_back(dest);
    }
    std::string list;
    for (const auto& r : renamed) list += r.second.u8string() + "\n";
    writeFileAtomic(oldListPath, list);
    return "";
}

void removeOldUpdateFiles(const std::string& oldListPath) {
    const auto list = readFile(oldListPath);
    if (!list) return;
    std::error_code ec;
    std::size_t start = 0;
    while (start < list->size()) {
        std::size_t end = list->find('\n', start);
        if (end == std::string::npos) end = list->size();
        const std::string path = list->substr(start, end - start);
        // Only the copies this app made.
        if (path.size() > 11 && path.compare(path.size() - 11, 11, ".old-update") == 0)
            fs::remove(fs::u8path(path), ec);
        start = end + 1;
    }
    fs::remove(fs::u8path(oldListPath), ec);
}

} // namespace dnd
