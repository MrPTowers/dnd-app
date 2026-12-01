#pragma once

namespace MyApp {

// Saves the roll history and the encounter in progress to <user config>/session.json and
// restores them at startup. Spell lists, favourites and loot settings save themselves.
void LoadSession();
void AutosaveTick(); // once per frame; writes at most every couple of seconds, only on change
void SaveSessionNow();

} // namespace MyApp
