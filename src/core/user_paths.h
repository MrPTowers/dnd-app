#pragma once

#include <functional>
#include <string>

namespace dnd {

using EnvLookup = std::function<const char*(const char*)>;

// Per-user configuration directory (not created):
//  - $DND_APP_CONFIG_DIR if set (tests, portable installs)
//  - Windows: %APPDATA%\dnd-app
//  - macOS:   ~/Library/Application Support/dnd-app
//  - other:   $XDG_CONFIG_HOME/dnd-app or ~/.config/dnd-app
// Falls back to "./dnd-app-config" when no home directory can be found.
std::string userConfigDirFor(const EnvLookup& env);

// userConfigDirFor(std::getenv), created on first use.
std::string userConfigDir();

// Path of a file inside userConfigDir().
std::string userFile(const std::string& name);

} // namespace dnd
