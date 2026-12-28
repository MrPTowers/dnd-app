#include "core/data_update.h"
#include "core/text.h"

#include "core/log.h"
#include "core/process.h"
#include "core/storage.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <set>

namespace dnd {

// The data/ subfolders whose listings are needed ("" is data/ itself).
static const std::vector<std::string>& dataListingFolders();

namespace fs = std::filesystem;
using nlohmann::json;

const std::vector<std::string>& dataListingFolders() {
    static const std::vector<std::string> folders = {"",          "spells", "bestiary", "class",
                                                     "generated", "book",   "adventure"};
    return folders;
}

bool isWantedDataFile(const std::string& path) {
    if (!endsWith(path, ".json")) return false;
    static const std::set<std::string> exact = {"loot.json",
                                                "items.json",
                                                "items-base.json",
                                                "magicvariants.json",
                                                "conditionsdiseases.json",
                                                "actions.json",
                                                "variantrules.json",
                                                "races.json",
                                                "feats.json",
                                                "optionalfeatures.json",
                                                "backgrounds.json",
                                                "books.json",
                                                "adventures.json",
                                                "spells/index.json",
                                                "spells/sources.json",
                                                "bestiary/index.json",
                                                "class/index.json",
                                                "generated/bookref-quick.json",
                                                "generated/bookref-dmscreen.json",
                                                "generated/gendata-tables.json"};
    if (exact.count(path) != 0) return true;
    return startsWith(path, "spells/spells-") || startsWith(path, "bestiary/bestiary-") ||
           startsWith(path, "class/class-") || isOnDemandDataFile(path);
}

bool isOnDemandDataFile(const std::string& path) {
    return endsWith(path, ".json") && (startsWith(path, "book/book-") || startsWith(path, "adventure/adventure-"));
}

std::vector<RemoteFile> parseDataListing(const std::string& text, const std::string& folder) {
    std::vector<RemoteFile> out;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_array()) return out;
    out.reserve(j.size());
    for (const auto& entry : j) {
        if (!entry.is_object() || entry.value("type", "") != "file") continue;
        const std::string name = entry.value("name", "");
        std::string path = folder;
        if (!path.empty()) path += '/';
        path += name;
        if (isWantedDataFile(path)) out.push_back({path, entry.value("sha", "")});
    }
    return out;
}

DataManifest parseDataManifest(const std::string& text) {
    DataManifest m;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return m;
    if (j.contains("checked") && j["checked"].is_number_integer()) m.checked = j["checked"].get<long long>();
    if (j.contains("files") && j["files"].is_object())
        for (const auto& [path, sha] : j["files"].items())
            if (sha.is_string()) m.files[path] = sha.get<std::string>();
    return m;
}

std::string dataManifestJson(const DataManifest& manifest) {
    json j;
    j["checked"] = manifest.checked;
    j["files"] = manifest.files;
    return j.dump(1);
}

std::string describeDataChanges(const std::vector<std::string>& paths) {
    std::vector<std::string> kinds;
    auto add = [&kinds](const std::string& k) {
        if (std::find(kinds.begin(), kinds.end(), k) == kinds.end()) kinds.push_back(k);
    };
    for (const auto& p : paths) {
        if (startsWith(p, "bestiary/"))
            add("monsters");
        else if (isOnDemandDataFile(p) || p == "books.json" || p == "adventures.json")
            add("books");
        else if (startsWith(p, "spells/"))
            add("spells");
        else if (startsWith(p, "class/"))
            add("classes");
        else if (startsWith(p, "generated/"))
            add("rules and tables");
        else if (startsWith(p, "item") || startsWith(p, "magicvariants") || startsWith(p, "loot"))
            add("items and loot");
        else
            add("rules and character options");
    }
    std::string s = std::to_string(paths.size()) + (paths.size() == 1 ? " file" : " files");
    for (std::size_t i = 0; i < kinds.size(); ++i) s += (i == 0 ? ": " : ", ") + kinds[i];
    return s;
}

bool dataUpdateDue(const DataManifest& manifest, long long now) { return now - manifest.checked >= 7LL * 24 * 3600; }

// ---- DataUpdater -------------------------------------------------------------------------------

DataUpdater::~DataUpdater() {
    cancel_ = true;
    if (thread_.joinable()) thread_.join();
}

void DataUpdater::start(const std::string& dataDir) {
    if (running_) return;
    if (thread_.joinable()) thread_.join();
    cancel_ = false;
    running_ = true;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        status_ = Status{};
        status_.state = State::Checking;
    }
    thread_ = std::thread(&DataUpdater::run, this, dataDir);
}

DataUpdater::Status DataUpdater::status() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

DataUpdater::Status DataUpdater::takeResult() {
    const std::lock_guard<std::mutex> lock(mutex_);
    Status s = status_;
    if (s.state == State::Done || s.state == State::UpToDate || s.state == State::Failed)
        status_ = Status{};
    else
        s = Status{}; // still running or idle: nothing to report
    return s;
}

void DataUpdater::set(State state, const std::string& message) {
    const std::lock_guard<std::mutex> lock(mutex_);
    status_.state = state;
    status_.message = message;
}

void DataUpdater::run(const std::string& dataDir) {
    const fs::path data = fs::u8path(dataDir);
    const fs::path staging = data.parent_path() / "update-staging";
    std::error_code ec;
    fs::remove_all(staging, ec);
    auto fail = [&](const std::string& message) {
        fs::remove_all(staging, ec);
        log::warning("5etools update: " + message);
        set(State::Failed, message);
        running_ = false;
    };

    const char* test = std::getenv("DND_5ETOOLS_SERVER"); // tests: "http://127.0.0.1:8000" in place of GitHub
    const std::string lists = test ? std::string(test) + "/contents/data"
                                   : std::string("https://api.github.com/repos/") + kFiveToolsRepo + "/contents/data";
    const std::string raw = test ? std::string(test) + "/raw/"
                                 : std::string("https://raw.githubusercontent.com/") + kFiveToolsRepo + "/main/data/";

    // 1. What the repository has now.
    std::vector<RemoteFile> remote;
    for (const auto& folder : dataListingFolders()) {
        if (cancel_) return fail("cancelled");
        std::string url = lists;
        if (!folder.empty()) url.append("/").append(folder);
        url += "?ref=main";
        const fs::path listing = staging / ("listing-" + (folder.empty() ? std::string("data") : folder) + ".json");
        if (const std::string error = downloadFile(url, listing.u8string()); !error.empty()) return fail(error);
        const auto text = readFile(listing.u8string());
        auto files = parseDataListing(text.value_or(""), folder);
        if (files.empty()) return fail("GitHub didn't list data/" + folder + " (rate limit? try again later)");
        remote.insert(remote.end(), files.begin(), files.end());
    }

    // Books and adventures are downloaded when first opened: only refresh the ones already here.
    remote.erase(std::remove_if(remote.begin(), remote.end(),
                                [&data](const RemoteFile& f) {
                                    return isOnDemandDataFile(f.path) && !fs::exists(data / fs::u8path(f.path));
                                }),
                 remote.end());

    // 2. What changed since the last download.
    const fs::path manifestPath = data / "manifest.json";
    DataManifest manifest = parseDataManifest(readFile(manifestPath.u8string()).value_or(""));
    const DataUpdatePlan plan =
        planDataUpdate(remote, manifest, [&data](const std::string& p) { return fs::exists(data / fs::u8path(p)); });
    const long long now =
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    if (plan.download.empty() && plan.remove.empty()) {
        manifest.checked = now;
        fs::create_directories(data, ec);
        writeFileAtomic(manifestPath.u8string(), dataManifestJson(manifest));
        fs::remove_all(staging, ec);
        set(State::UpToDate, "The 5etools data is up to date");
        running_ = false;
        return;
    }

    // 3. Download the changes next to the data; the old files stay in use until all are here.
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        status_.state = State::Downloading;
        status_.total = static_cast<int>(plan.download.size());
    }
    for (const auto& f : plan.download) {
        if (cancel_) return fail("cancelled");
        if (const std::string error = downloadFile(raw + f.path, (staging / "data" / fs::u8path(f.path)).u8string());
            !error.empty())
            return fail(error);
        const std::lock_guard<std::mutex> lock(mutex_);
        ++status_.done;
    }

    // 4. Swap them in.
    std::vector<std::string> changed;
    changed.reserve(plan.download.size() + plan.remove.size());
    for (const auto& f : plan.download) {
        const fs::path target = data / fs::u8path(f.path);
        fs::create_directories(target.parent_path(), ec);
        fs::remove(target, ec);
        fs::rename(staging / "data" / fs::u8path(f.path), target, ec);
        if (ec) return fail("couldn't replace " + f.path + ": " + ec.message());
        manifest.files[f.path] = f.sha;
        changed.push_back(f.path);
    }
    for (const auto& path : plan.remove) {
        fs::remove(data / fs::u8path(path), ec);
        manifest.files.erase(path);
        changed.push_back(path);
    }
    manifest.checked = now;
    writeFileAtomic(manifestPath.u8string(), dataManifestJson(manifest));
    fs::remove_all(staging, ec);
    log::info("5etools update: " + describeDataChanges(changed));
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        status_.state = State::Done;
        status_.message = describeDataChanges(changed);
        status_.changed = std::move(changed);
    }
    running_ = false;
}

} // namespace dnd
