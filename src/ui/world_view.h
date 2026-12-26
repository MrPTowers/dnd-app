#pragma once

// Which world the app is looking at (#528): the open campaign's. Its calendar, timeline and folders are used, and lists
// from the vault show its notes and the ones outside every world, or all of them with the "All worlds" switch.

#include "core/worlds.h"

#include <string>

namespace MyApp {

// The open campaign's world among the vault's. Cheap: kept until the vault, the campaign or the switch changes.
const dnd::WorldScope& CurrentWorldScope();
// Changes whenever the vault's notes, the world or the switch do: lists built from the vault are kept by it. -2 without
// a vault.
int WorldViewGeneration();
// Whether lists show this note or folder.
bool InShownWorld(const std::string& path);
// The "All worlds" checkbox, on its own or after what's before it in the row. Draws nothing while the vault has one
// world.
void DrawAllWorldsSwitch(bool sameRow = true);

} // namespace MyApp
