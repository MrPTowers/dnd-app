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
