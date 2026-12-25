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
