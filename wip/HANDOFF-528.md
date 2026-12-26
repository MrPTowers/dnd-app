# #528: new world and new vault

Branch `wip/528-new-world`, on top of `wip/262-paths`. Waits behind 1.1.0 and the epics before it. In order: one world
per vault is no longer assumed, #441 (new world), #527 (new vault; its open questions are still to ask).

## Decided (asked 2026-12-26)
- **Lists** (Relations, Maps, settlements, monsters, notes): only the open campaign's world, with an "All worlds" switch
  that is hidden while the vault has one world. Notes outside every world folder always show.
- **New world is offered in** the campaign switcher (and the Campaign page), the command palette and Home.
- **Folders:** the app's own names: Campaigns, Characters/NPCs, World Lore/Creatures, Items and Shops, Places, Maps.
- **Note names:** "<World> Calendar" and "<World> Timeline", so links are clear. Existing notes keep their names.
- **Calendar:** optional; the dialog asks for numbers only (12 months, 30 days, 7 weekdays filled in), names come later
  in the calendar editor.
- **First campaign:** optional; without one, the world shows in the campaign switcher with no campaigns yet.
- **It can bring along** from the open campaign: campaign settings (not the note folders), characters, world homebrew.

## State
- **Built: one world per vault is no longer assumed.** `src/core/worlds.*` (which world a note is in, and its calendar,
  timeline and other one-per-world notes), `src/ui/world_view.*` (the open world, the "All worlds" switch, and
  `WorldViewGeneration()`, which lists built from the vault are kept by). The switch is one setting shared by every list
  (`all_worlds`). Music, Ambience Presets and TaleSpire Minis: the world's own note, else the one the vault has.
  Tidying (Reorganize) only touches the open world and what's outside every world.
- **Built: #441.** `src/core/new_world.*`, `src/ui/world_new.cpp`; its layout is approved.
  `--show new-world` opens it.
- Calendar month names can have more than one word now ("Month 1", "High Sun").
- The map maker's own list shows the open world's Maps folder only, without the switch.

## #527, decided (asked 2026-12-26)
- **From:** the built-in starter, one of your vaults, or a saved template. **Where:** any folder; one with files in it
  becomes a vault and gets only what's missing, nothing there is changed.
- **Obsidian settings copied:** look and basic settings, and plugin settings. Not the plugins, not the workspace, sync or
  account files. Saving a template file has "Include plugin settings", off at first, with a warning.
- **Folders:** a list to tick; ones named after places start unticked; the old world's folder gets the new name.
- **Also copied, each with a tick:** Tags.md meanings, the calendar (no holidays or events), world homebrew, Music and
  Ambience Presets.
- **Saved templates:** one `.dndvault` file each (a zip) in the app's settings folder, in a list; save a copy, add one.
- **Recommended plugins note:** Templater, Fantasy Statblocks, Leaflet, Dataview.
- **Window:** three steps (where and from what; what comes along; first world).
- Offered in the vault picker (Settings, and with no vault connected), the command palette, and later #228's wizard.

**Built.** `src/core/vault_template.*` (starter, a vault's structure, `.dndvault` files, making the vault),
`src/ui/vault_new.cpp` (both windows; `--show new-vault`, `--show save-vault-template`), `src/core/zip_file.*` with its
test, the same files as on `wip/405-campaign-export` (keep one copy when that lands). Files from others are read by a
list of allowed paths. Its layout is approved. Not tried on Windows: the Browse, add and save-a-copy
file windows (this machine has none).

Left for the end: changelog, version, `docs/dm-guide.md`.

## Next epic
#263 (random generation in the map maker) is skipped: the user doesn't want generated maps (2026-12-26). The issue is
still open on GitHub for them to close. #228 comes next.
