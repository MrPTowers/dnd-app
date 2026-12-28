#pragma once

// The settings of the open campaign's world (core/world_settings.h) and the folder layout they give.

#include "core/folder_layout.h"
#include "core/world_settings.h"

#include <string>

namespace MyApp {

// Read again when the file changes, by syncing too.
const dnd::WorldSettings& CurrentWorldSettings();
// False with a toast when it can't be written.
bool SaveWorldSettings(const dnd::WorldSettings& settings);

// Where the world's notes go by its settings, kept until the vault or the settings change. Only with a vault.
dnd::FolderLayout& CurrentFolderLayout();

} // namespace MyApp
