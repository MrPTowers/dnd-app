#include "ui/vault_store.h"

#include "core/log.h"
#include "ui/app_state.h"

#include <imgui.h>

namespace MyApp {

namespace {
constexpr double kRefreshInterval = 3.0;
}

VaultStore& vaultStore() {
    static VaultStore store;
    return store;
}

VaultStore::~VaultStore() {
    if (worker_.joinable()) worker_.join();
}

void VaultStore::startWorker(bool fullOpen) {
    if (worker_.joinable()) worker_.join();
    busy_ = true;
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
                const bool changed = !index_.isOpen() || result_->generation() != index_.generation() ||
                                     result_->notes().size() != index_.notes().size();
                if (changed) index_ = std::move(*result_);
            }
            result_.reset();
            if (index_.isOpen() && root_ == index_.root() && index_.generation() <= 1)
                dnd::log::info("Vault indexed: " + std::to_string(index_.notes().size()) + " notes");
        }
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
