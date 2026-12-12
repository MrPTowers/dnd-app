#include "ui/vault_store.h"

#include "core/log.h"
#include "core/storage.h"
#include "ui/app_state.h"

#include <imgui.h>

#include <algorithm>

namespace MyApp {

namespace {
constexpr double kRefreshInterval = 3.0;
}

VaultStore& vaultStore() {
    static VaultStore store;
    static const bool observing = [] {
        dnd::setFileWriteObserver(
            [](const std::string& path, const std::string& content) { store.noteWritten(path, content); });
        return true;
    }();
    (void)observing;
    return store;
}

void VaultStore::noteWritten(const std::string& absolutePath, const std::string& content) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (watchedRoot_.empty()) return;
    std::string a = absolutePath, r = watchedRoot_;
    std::replace(a.begin(), a.end(), '\\', '/');
    std::replace(r.begin(), r.end(), '\\', '/');
    while (!r.empty() && r.back() == '/') r.pop_back();
    if (a.size() <= r.size() + 1 || a.compare(0, r.size(), r) != 0 || a[r.size()] != '/') return;
    pending_[a.substr(r.size() + 1)] = {content, ++writeSerial_, false};
}

VaultStore::~VaultStore() {
    if (worker_.joinable()) worker_.join();
}

void VaultStore::startWorker(bool fullOpen) {
    if (worker_.joinable()) worker_.join();
    busy_ = true;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        workerSerial_ = writeSerial_; // writes after this may be missing from what the scan reads
    }
    // The worker gets its own copy; the UI keeps using index_ until the result is swapped in.
    worker_ = std::thread([this, copy = fullOpen ? dnd::VaultIndex{} : index_, root = root_, fullOpen]() mutable {
        if (fullOpen)
            copy.open(root);
        else
            copy.refresh();
        std::lock_guard<std::mutex> lock(mutex_);
        result_ = std::move(copy);
        busy_ = false;
    });
}

void VaultStore::tick() {
    const std::string& wanted = settings().vaultPath;
    const double now = ImGui::GetTime();

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (result_) {
            if (result_->root() == root_) {
                // The app's writes made while the scan ran win over what it read (#453); earlier ones it has seen.
                for (auto it = pending_.begin(); it != pending_.end();) {
                    if (it->second.serial > workerSerial_) {
                        result_->setText(it->first, it->second.text);
                        ++it;
                    } else {
                        it = pending_.erase(it);
                    }
                }
                const bool changed = !index_.isOpen() || result_->generation() != index_.generation() ||
                                     result_->notes().size() != index_.notes().size();
                if (changed) index_ = std::move(*result_);
            }
            result_.reset();
            if (index_.isOpen() && root_ == index_.root() && index_.generation() <= 1)
                dnd::log::info("Vault indexed: " + std::to_string(index_.notes().size()) + " notes");
        }
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        watchedRoot_ = root_;
        for (auto& [path, write] : pending_)
            if (!write.applied) write.applied = index_.setText(path, write.text) || true;
    }

    if (wanted != root_) { // vault connected, changed or disconnected
        if (busy_) return; // wait for the running scan to finish first
        root_ = wanted;
        index_.close();
        if (!root_.empty() && dnd::isObsidianVaultPath(root_)) startWorker(true);
        refreshDue_ = now + kRefreshInterval;
        return;
    }
    if (!index_.isOpen() || busy_ || now < refreshDue_) return;
    refreshDue_ = now + kRefreshInterval;
    startWorker(false);
}

} // namespace MyApp
