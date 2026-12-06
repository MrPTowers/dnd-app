#include "ui/vault_file.h"

#include "core/reorganize.h" // detectWorldFolder
#include "core/world_homebrew.h"
#include "ui/campaign_store.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"

#include <imgui.h>

namespace MyApp {

bool SaveOrToast(const std::string& path, const std::string& text, const std::string& what) {
    std::string error;
    if (dnd::writeFileAtomic(path, text, &error)) return true;
    Toast("Couldn't save " + what + ": " + error, ToastKind::Error);
    return false;
}

bool CreateVaultNote(const std::string& rel, const std::string& text) {
    std::string error;
    if (!dnd::writeFileAtomic(vaultStore().index().absolutePath(rel), text, &error)) {
        Toast("Couldn't create the note: " + error, ToastKind::Error);
        return false;
    }
    vaultStore().refreshSoon();
    Toast("Created " + rel, ToastKind::Success);
    return true;
}

std::string CurrentWorldFolder() {
    if (!vaultStore().ready()) return "";
    std::string world;
    if (campaigns().active() && dnd::worldFolderOfCampaign(campaigns().campaign->folder(), world)) return world;
    return dnd::detectWorldFolder(vaultStore().index());
}

bool VaultFileWatch::update(VaultFileScope scope, const std::function<std::string(const std::string&)>& pathFor) {
    const VaultStore& vault = vaultStore();
    const bool placed = vault.ready() && (scope == VaultFileScope::World || campaigns().active());
    const std::string folder = !placed                             ? ""
                               : scope == VaultFileScope::Campaign ? campaigns().campaign->folder()
                                                                   : CurrentWorldFolder();
    const std::string key = placed ? vault.root() + "|" + folder : "";
    if (key != key_) {
        key_ = key;
        folder_ = folder;
        rel_ = placed ? pathFor(folder) : "";
        abs_ = placed ? vault.index().absolutePath(rel_) : "";
        stamp_ = {};
        return true;
    }
    if (abs_.empty()) return false;
    const double now = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    if (now - checked_ < 2.0) return false;
    checked_ = now;
    return dnd::fileStamp(abs_) != stamp_;
}

std::optional<std::string> VaultFileWatch::read() {
    stamp_ = abs_.empty() ? dnd::FileStamp{} : dnd::fileStamp(abs_);
    if (!stamp_.exists) return std::nullopt;
    return dnd::readFile(abs_);
}

bool VaultFileWatch::write(const std::string& text, const std::string& noPlaceMessage) {
    if (abs_.empty()) {
        Toast(noPlaceMessage, ToastKind::Error);
        return false;
    }
    std::string error;
    if (!dnd::writeFileAtomic(abs_, text, &error)) {
        Toast("Couldn't save " + rel_ + ": " + error, ToastKind::Error);
        return false;
    }
    stamp_ = dnd::fileStamp(abs_);
    return true;
}

} // namespace MyApp
