#include "ui/world_settings.h"

#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/world_view.h"

#include <optional>

namespace MyApp {

namespace {
struct Settings {
    VaultFileWatch file;
    dnd::WorldSettings now;
};
Settings& state() {
    static Settings s;
    return s;
}
} // namespace

const dnd::WorldSettings& CurrentWorldSettings() {
    Settings& s = state();
    if (s.file.update(VaultFileScope::World, dnd::worldSettingsPath))
        s.now = dnd::parseWorldSettings(s.file.read().value_or(""));
    return s.now;
}

bool SaveWorldSettings(const dnd::WorldSettings& settings) {
    CurrentWorldSettings(); // of the world that's open now
    Settings& s = state();
    if (!s.file.write(dnd::serializeWorldSettings(settings), "Connect a vault first")) return false;
    s.now = settings;
    return true;
}

dnd::FolderLayout& CurrentFolderLayout() {
    static std::optional<dnd::FolderLayout> layout;
    static int generation = -3;
    static std::map<std::string, std::string> rules;
    const auto& now = CurrentWorldSettings().folders;
    if (!layout || generation != WorldViewGeneration() || rules != now) {
        generation = WorldViewGeneration();
        rules = now;
        layout.emplace(vaultStore().index(), CurrentWorldScope(), CurrentWorldFolder(), rules);
    }
    return *layout;
}

} // namespace MyApp
