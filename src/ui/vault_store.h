#pragma once

#include "core/vault.h"

#include <atomic>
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

private:
    void startWorker(bool fullOpen);

    dnd::VaultIndex index_;
    std::string root_;
    std::thread worker_;
    std::atomic<bool> busy_{false};
    std::mutex mutex_;
    std::optional<dnd::VaultIndex> result_;
    double refreshDue_ = 0.0;
};

VaultStore& vaultStore();

} // namespace MyApp
