# Plan: links to notes, permanent IDs and the folder layout

Two parts of one epic. No issue numbers yet: the user makes the issues. Steps 1 and 2 are built (see Progress). It starts from
`wip/263-city-maps` and goes before the map epics are released, since `.worldmap` files haven't shipped and their format
can still change without converting anyone's maps. 1.1.0 (#511) isn't affected.

## Decided with the user

- **Links:** one shared layer for everything that links to a note, plus a permanent ID in **every note in the world**,
  campaign notes included. Templates and the app's `DnD Toolbox` data folders are left out.
- **Layout:** places nest, the rest goes by type (below).
- **New note types:** Building, District, Landmark, Natural feature.
- **Shops:** a shop in a town goes in that town's `Buildings`, tagged `shop` and `building`. Others: `World Lore/Shops`.
- **NPCs:** `Characters/NPCs/<landmass>`, from their location; directly in `NPCs` without one.
- **Notes there are already:** nothing moves by itself. *Tidy the vault* offers the new layout with a preview, ticks and undo.
- **The app can rename and move a single note**, and updates every link to it, with a backup.

## What's wrong today (tested on a made-up vault)

- *Tidy the vault* (`rewriteLinks`) skips code blocks and never opens `.worldmap` files: a map keeps the old path of a
  moved note, and of its own picture.
- Republishing doesn't update the map note's "Places" list, so later places aren't in "Linked from" or Obsidian's graph.
- The map pickers show a title once even when several notes have it, from every world, and can open the wrong one.
- The health check doesn't see links in `dnd-map` and `leaflet` blocks or in `.worldmap` files.
- `LayoutFolder` has no folder for settlements, regions, nations, landmasses, groups or gods.
- A folder setting (`folder-npc`...) is kept per campaign, though these notes are shared by the world.

## Part 1: links and IDs

### The ID
- A property `dnd-id: k7m2q9x4`: 8 random letters and digits, checked against the vault's others.
- **First time:** a window says how many notes get one, makes a backup, then writes them on a thread with progress. It
  can be put off: until then links work by name, as now. Every note's modified date changes once, and says so.
- **Later notes** (made in Obsidian): when they've been left alone for a few minutes, never while being typed in.
- **Left alone and listed** (tested; `Note::set` garbles them today): properties that are never closed, a `---` line on
  top that isn't properties, and a byte order mark at the start.
- **Two notes with one ID** (a copy made in Obsidian): the one that had it first on this computer keeps it, the other
  gets a new one; with nothing to go by, the health check asks. Links of the two are told apart by their name.
- **Two computers giving the same note an ID before syncing:** one ID wins, and links with the lost one are found by
  name and corrected.
- Not in players' pictures, pages and handouts: `playerSafeText` drops properties already; a test keeps it so.
- Campaign export (#405) keeps IDs, so an import recognizes notes. An ID that's another note's there gets replaced.

### The link
- `NoteLink { id, name }` in a new `src/core/note_links.h`. `name` is the title, or the path when several notes share the
  title. Found by ID first, then by name.
- In `.worldmap` files and the `dnd-map` block, the names stay where they were and one table per file gives their IDs
  (`"ids"`, and `id: <id> | <name>` lines): a name is one note in a file, so undoing and copying keep working. 1.0.5 skips
  lines it doesn't know, but would read a further field of `place:` as part of the note's name.
- `[[links]]` in notes and leaflet blocks stay plain links, so Obsidian and its plugins still understand them.

### One list of all links
- Every kind of file that links to notes has one reader and one writer: note text, properties, `dnd-map`, `leaflet`,
  `.worldmap`. New things that link add theirs there and get all of this:
  - "Linked from", the health check, *Tidy the vault*, rename and move, and the campaign export.
- **Renamed or moved in Obsidian:** each computer remembers where it last saw each ID. When one turns up elsewhere, maps
  follow it at once; the old names in blocks are listed, with one button to update them.
- Publishing also refreshes the "Places" list, and keeps what the user wrote around it.

### In the app
- **One picker** in place of the map maker's, the route window's and the World page's: this world first, the folder
  beside titles that repeat, fitting types on top (settlements for a town), and **New note...** with the right template
  and folder.
- **On maps** in a note: each map it's on; a click opens the map at that spot. Hidden places show, marked as hidden.
- **Rename** and **Move** on the Notes page. As in *Tidy the vault*, moving waits until Obsidian is closed.

## Part 2: folders

```
My World/
  Places/
    Northlands/                 a landmass
      Northlands.md
      Nations/
      Regions/
      Landmarks/                ruins, dungeons, towers, shrines
      Natural Features/         rivers, lakes, forests, ranges
      Settlements/
        Elford.md               nothing in it yet
        Port Ash/               a town with something in it
          Port Ash.md
          Districts/
          Buildings/            shops of the town too
    Natural Features/           seas, and what spans landmasses
  Characters/NPCs/Northlands/
  Groups/
  World Lore/
    Creatures/  Items/  Shops/  Gods/
  Maps/
    World/  Cities/
  Campaigns/                    as now
```

- **A world without landmasses** has `Nations`, `Settlements`... directly in `Places`. So does a place whose landmass isn't known.
- **A town's own folder** is made with the first note that goes in it. `Settlements/Port Ash.md` beside
  `Settlements/Port Ash/` works too (`folderNote` knows both), so nothing has to move while Obsidian is open;
  *Tidy the vault* puts the note in its folder.
- **Where a new note goes** comes from what it's made from: a building or district from the city map's town, a town on a
  world map from the region or landmass it's in, when the map says so. The picker shows the folder, and it can be changed.
- **What a note says beats where it is:** the folder follows its properties (`settlement`, `landmass`, `location`).
- **Groups, gods, fields, technology:** `Groups`, `World Lore/Gods`, `World Lore/Fields`, `World Lore/Technology`.

### New types (tag, properties)
| Type | Tag | Properties |
|---|---|---|
| Building | `building` | type, settlement, district, owner, status |
| District | `district` | settlement, type, ruler, status |
| Landmark | `landmark` | type, region, nation, landmass, status |
| Natural feature | `natural-feature` | type, region, landmass |

Each gets an improved template like the other types (#523), a place in the starter vault and `Tags.md`, the health check
and the property fills. The sections are shown to the user first.

### Which folder wins
1. A folder the user set for the type, now kept **per world**. A campaign's old `folder-*` still counts until then.
2. The new layout, in new worlds and in worlds where the user chose it.
3. Otherwise as now: where most notes of the type are, then the app's default.

*Tidy the vault* learns folders from the notes, so by itself it would call today's places right. It gets a first step:
each type with its folder now and the proposed one, to accept, change or keep. Then the usual preview. Maps move with
their picture, players' picture and note together, and the map maker's list looks in subfolders.

## Order
1. Links and IDs in `src/core`, the file formats, the readers and writers. Tests with renamed, moved, copied and same-named notes.
2. *Tidy the vault*, publishing, "Linked from" and the health check use them.
3. Giving the vault its IDs: the window, the backup, later notes.
4. The four types and their templates.
5. The folder layout: rules per world, new worlds and vaults, the step in *Tidy the vault*.
6. The picker with New note.
7. On maps; rename and move.
8. DM guide; a 5,000-note vault stays smooth (#463); overflow checks.

Everything is tried on made-up vaults, never the user's. The user tries steps 3 and 5 on a copy of theirs first.

## To show the user before building
- The four templates' sections.
- The ID window, the folder step in *Tidy the vault*, the picker, and On maps.

## Later, not in this
- Notes for battle map rooms and tokens, encounters and timeline entries.

## Progress
- **1 and 2, built and tested:** `link_text` (reads and changes every kind of link, IDs) and `note_links` (follows notes,
  relinks the vault). *Tidy the vault* uses it, and moves a map with its `.worldmap`, pictures and note together; the
  session page's pins and the handouts follow too. Saving places no longer rewrites a map's whole note, which lost what
  the user wrote there: `updateMapNote`. Tried in the app: a note renamed outside it is followed by map and list.
- **8, done:** the DM guide ("Where notes go, and links that last"). A vault of 5,000 notes: opening 50 ms, the picker
  0.2 ms a frame, giving 5,000 IDs without a slow frame, planning 5,000 moves 0.1 s, moving them 0.3 s, one rename 0.1 s.
  Nothing sticks out on any page or map view.
- **7, built, approved by the user:** `note_move` in core (one note, with its own folder; uses `applyReorganization`, so the backup,
  the undo and the list of past reorganizations are the same) and in ui (the dialog). A character's `pcNote` follows a
  rename. `NoteOnMaps` and `ShowOnMap` in `world_maps.cpp`. A label on a map and a note's own heading keep their words.
- **6, built, approved by the user:** `note_picker` in core (which notes, in what order, what a new one starts with) and in ui (the
  widget and its New note dialog), used by the map maker, the route window and the World page. The Notes page's dialog
  asks what a building, town... is in. On a world map a new note is in the smallest region with a note around it.
- **5, built and tested, approved by the user:** `folder_layout` (core) decides by the rules in `World.json` (`folders`: type
  to `*` for this layout, or a folder; a type that isn't there goes where its notes are). New worlds start with all of
  it, and with IDs. The Tidy window has two tabs, folders by type and what moves. The map maker lists maps in subfolders
  and elsewhere in the world. Pickers that know the place a note is made for pass it to `LayoutFolder(kind, at)`.
- **4, built and tested:** the four types; *Settings > Obsidian vault* adds templates a vault lacks; new shop notes with a
  place are tagged `building` too (their `settlement` is a size, `location` links the town), and aren't held to its template.
- **3, built and tested, its window shown to the user:** `note_ids` (core and UI). The window comes up once per world, or
  from *Vault health*; `<world>/DnD Toolbox/World.json` says a world's notes have IDs. Later notes get theirs after 3
  minutes without a change. Backups: `vault-backups/note-ids-<time>` on the computer. Where each ID was last seen, and its
  former names: `note-ids/<vault>.json` there. *Vault health* lists links to renamed notes, with one button, and notes
  sharing an ID that this computer never saw. 5,000 notes: 0.5 s to give them, 2 ms to check.
