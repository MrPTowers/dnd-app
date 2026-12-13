#pragma once

#include "core/vault.h"

#include <atomic>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace MyApp {

// The Obsidian vault index, built and refreshed on a background thread (over WSL's /mnt/c a
// full scan takes seconds) and swapped in on the UI thread when ready.
class VaultStore {
public:
    ~VaultStore();

    const dnd::VaultIndex& index() const { return index_; }
    bool ready() const { return index_.isOpen(); }
    bool busy() const { return busy_; }
    const std::string& root() const { return root_; }

    // Call once per frame: (re)opens the vault from the settings, swaps in finished scans
    // and starts a refresh every few seconds.
    void tick();
    // Refresh as soon as possible (e.g. right after the app wrote a note).
    void refreshSoon() { refreshDue_ = 0.0; }

    // The app wrote a file (from writeFileAtomic's observer, any thread): kept so a refresh that read the vault
    // before the write can't bring the older text back (#453).
    void noteWritten(const std::string& absolutePath, const std::string& content);

private:
    void startWorker(bool fullOpen);
    struct PendingWrite {
        std::string text;
        unsigned long long serial = 0;
        bool applied = false; // put into index_ already
    };
    std::map<std::string, PendingWrite> pending_; // by vault-relative path, under mutex_
    unsigned long long writeSerial_ = 0;          // under mutex_
    unsigned long long workerSerial_ = 0;         // writeSerial_ when the running scan started
    std::string watchedRoot_;                     // root_ as the observer sees it, under mutex_

    dnd::VaultIndex index_;
    std::string root_;
    std::thread worker_;
    std::atomic<bool> busy_{false};
    std::mutex mutex_;
    std::optional<dnd::VaultIndex> result_;
    double refreshDue_ = 0.0;
    std::atomic<double> scanSeconds_{0.0}; // how long the last scan took (#463)
};

VaultStore& vaultStore();

// A file's stamp, checked at most once a second (#463): for code that runs every frame, since each check is a round
// trip on a network drive or WSL's /mnt/c. Code that saves still uses dnd::fileStamp.
dnd::FileStamp RecentFileStamp(const std::string& path);
// dnd::isObsidianVault, likewise.
bool RecentIsObsidianVault(const std::string& path);

} // namespace MyApp
