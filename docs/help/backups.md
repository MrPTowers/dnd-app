---
title: Backups and undo
section: The app
order: 20
---
- **Your notes are plain files.** Back the vault up the way you like: Obsidian Sync, a synced folder or a copy.
- **Undo a delete:** deleting something shows a notice with **Undo**, and **Ctrl+Z** does the same.
- **Undo a move:** renaming, moving and reorganizing notes can be undone. **Settings → Obsidian vault → Reorganize
  vault...** lists the past moves.
- **Moving notes and giving them IDs** keeps copies of its own in `vault-backups`, in the settings folder.

## Earlier versions

- **Every file the app saves** keeps its earlier versions: characters, encounters, homebrew, notes you edit in the app and
  your settings (never the Cloudflare token). That's at most one every 5 minutes, and always one before something is
  deleted, restored, imported or fixed.
- **Once a day** the app also backs up all of its data, session notes, timelines and calendars, for every campaign in the
  vault, with the changes you made in Obsidian. Everything stays for 30 days, then one a week for 6 months.
- **Other notes** aren't in the daily backup, so back up the vault itself too.

## Restore something

**Settings → Backups → Browse backups** shows them **by day** or **by file**, with what's different from now. Restore a
whole day, the files you tick, or one version of one file. **Undo** takes a restore back.

## Where they are

- They're in a folder outside your vault, so Obsidian doesn't sync them. **Change** moves them, for example to another
  drive. Don't share one folder between two computers.
- They take at most 1 GB, which you can change. When it's full, the oldest go first.
- **Backups stopped** at the bottom means the folder can't be reached.

Your settings are in `%APPDATA%\dnd-app` on Windows and `~/.config/dnd-app` on Linux.
