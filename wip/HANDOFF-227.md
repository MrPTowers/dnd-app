# Backups and history (#227): handoff

Branch from `wip/405-campaign-export` (shares its zip code and file preview). Waits for 1.1.0, #260 and #405. Delete this
file before merging.

## Decisions (on top of the issue's)
- **Edits made outside the app** (Obsidian, another computer): in the daily snapshot, and as a version just before the
  app overwrites them.
- **Notes edited on the Notes page:** versions, but not in the daily snapshot (app data, session notes, timeline and
  calendar only).
- **Space:** a limit, 1 GB at first, changeable; the oldest go first. Settings shows how much is used.
- **Pictures** in the app's folders: yes, each stored once.
- **Daily snapshot:** every campaign and world in the vault.
- **Restoring a snapshot:** files made after it are left; the preview lists them with a tick box to remove them.
- **Old copies** in the vault's hidden folder stay there; new ones (template and health fixes, imports) go to the backups.
- **Failures:** one notice, then a small warning in the status bar until it works again. Saving always continues.

## Built
- `src/core/backups.*` (store, retention, snapshots, restore), `sha256.*`, `text_diff.*`; hooks in `storage.*`
  (`setFileKeeper`, `KeepVersion`, `renameFile`); `src/ui/backups.*` (the thread, the daily snapshot, failures, moving the
  folder) and `src/ui/backups_window.cpp` (the card and the window).
- Settings, spell lists and loot presets are written with `writeFileAtomic` now. #405's import keeps what it replaces in
  the backups; its undo reads it from there, and those contents are never pruned.
- A restored character keeps the player link it has now. The settings are shown with their keys hidden.
- Screenshots: `--page settings --show backups`, `backups:file:<name in the backups>`.
- The vault reorganizer keeps its own copies and undo in the settings folder, as before.
- Next: the user looks at it; then it waits for 1.1.0, #260 and #405 (changelog, version, one commit).
