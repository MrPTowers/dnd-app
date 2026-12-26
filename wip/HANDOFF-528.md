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
- **Built: #441.** `src/core/new_world.*`, `src/ui/world_new.cpp`; its layout waits for the user's word.
  `--show new-world` opens it.
- Calendar month names can have more than one word now ("Month 1", "High Sun").
- The map maker's own list shows the open world's Maps folder only, without the switch.

## Next: #527, questions first
Obsidian settings and plugins copied from a vault, the template file and where it's kept, a folder that isn't empty.
