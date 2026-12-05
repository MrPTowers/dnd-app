#pragma once

// Downloading and updating the 5etools data the app uses (the same files as
// scripts/fetch_5etools.sh) into the per-user data folder. GitHub directory listings give each
// file's hash, so an update only downloads the files that changed.

#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dnd {

inline constexpr const char* kFiveToolsRepo = "5etools-mirror-3/5etools-src";

struct RemoteFile {
    std::string path; // relative to data/: "bestiary/bestiary-mm.json"
    std::string sha;  // git blob hash
};

// The data/ subfolders whose listings are needed ("" is data/ itself).
const std::vector<std::string>& dataListingFolders();
// Files of one GitHub "contents" listing (JSON array) under data/<folder>, keeping only the
// files the app uses.
std::vector<RemoteFile> parseDataListing(const std::string& json, const std::string& folder);
bool isWantedDataFile(const std::string& path);
// Book and adventure texts: downloaded the first time they're opened, then kept up to date.
bool isOnDemandDataFile(const std::string& path);

// manifest.json in the data folder: the hash of every downloaded file and the last check time.
struct DataManifest {
    long long checked = 0; // unix seconds of the last successful check
    std::map<std::string, std::string> files;
};
DataManifest parseDataManifest(const std::string& json);
std::string dataManifestJson(const DataManifest& manifest);

struct DataUpdatePlan {
    std::vector<RemoteFile> download; // new or changed (or missing on disk)
    std::vector<std::string> remove;  // no longer in the repository
};
// `present` says whether a file exists on disk (a file in the manifest but deleted is fetched again).
template <typename Present>
DataUpdatePlan planDataUpdate(const std::vector<RemoteFile>& remote, const DataManifest& manifest, Present present) {
    DataUpdatePlan plan;
    for (const auto& f : remote) {
        const auto it = manifest.files.find(f.path);
        if (it == manifest.files.end() || it->second != f.sha || !present(f.path)) plan.download.push_back(f);
    }
    for (const auto& [path, sha] : manifest.files) {
        bool still = false;
        for (const auto& f : remote) still = still || f.path == path;
        if (!still) plan.remove.push_back(path);
    }
    return plan;
}

// "12 files: monsters, spells" for the toast after an update.
std::string describeDataChanges(const std::vector<std::string>& paths);

// True when the last check is at least a week old.
bool dataUpdateDue(const DataManifest& manifest, long long now);

// Runs a check / download on a background thread; the UI polls it.
class DataUpdater {
public:
    enum class State { Idle, Checking, Downloading, Done, UpToDate, Failed };

    struct Status {
        State state = State::Idle;
        int done = 0, total = 0;
        std::string message;              // error or summary
        std::vector<std::string> changed; // downloaded / removed files (Done)
    };

    ~DataUpdater();
    // Starts unless already running. dataDir: the per-user data folder.
    void start(const std::string& dataDir);
    void cancel() { cancel_ = true; }
    bool running() const { return running_; }
    Status status() const;
    // Returns Done / UpToDate / Failed once (then Idle); the UI reloads on Done.
    Status takeResult();

private:
    void run(const std::string& dataDir);
    void set(State state, const std::string& message = "");

    mutable std::mutex mutex_;
    Status status_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> cancel_{false};
};

} // namespace dnd
