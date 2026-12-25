# Campaign export (#405): handoff

Branch from `main` (1.0.5). Waits for 1.1.0 (#511) and #260 like #261 does. Delete this file before merging.

## Decisions (on top of the issue's)
- **World notes:** follow links all the way, never into other campaigns' folders.
- **Media:** pictures, maps and PDFs the exported notes use always go in. Audio is a checkbox with its size, off at first.
- **App settings** (spell lists, theme, shortcuts...): a checkbox in the move export, on at first; the import asks before
  it replaces them. Never in the co-DM export. Never the Cloudflare token.
- **No vault on the new computer:** pick an existing vault, or an empty folder that becomes a new Obsidian vault.
- **Whispers:** included in the co-DM export too.
- **Pausing on the old computer:** a new pause for that one campaign; its links stay up for the new computer.
- **Changed files:** nothing is chosen at first; Import is off until every one has keep mine / replace / keep both (also
  for all at once). Identical files are skipped.
- **Safety copy:** replaced files go to the vault's hidden backups folder first, and "Undo import" puts everything back.
- **Where:** Settings only, one card with both export and import.
- **World app data** (homebrew, collections, world encounter setups, Timeline, tables): in both exports.
- **How many:** co-DM always one campaign; a move starts with the open one and can take others of the same vault.
- **Protection:** a plain zip with a clear warning ("treat it like a password, delete it after importing"). No password.

## Built
- `src/core/zip_file.*` (own zip writer and reader), `src/core/campaign_bundle.*` (what goes in, portable picture paths,
  compare, import, undo), `src/ui/move_share.cpp` (the card and both windows), one campaign's pause in `cloud_sync.*`.
- Player links: the co-DM zip has no `playerToken` in any JSON, no `Invite.json`, no pages, keys or settings (tested).
- Screenshots: `--page settings --show export`, `export:co-dm`, `import:<zip>`.
- Not exported: other pairings (TaleSpire Symbiote), window size, `.obsidian`. "Keep both" isn't offered for the app's own
  data files, which it reads by name.
- Next: the user tests it later (their words, no approval yet); then it waits for 1.1.0 and #260 (changelog, version, one commit).
