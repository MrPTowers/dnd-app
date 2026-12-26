---
title: Where notes go
section: World
order: 20
---
The app knows a note's type by its tag: `npc`, `pc`, `group`, `landmass`, `nation`, `region`, `settlement`, `district`,
`building`, `landmark`, `natural-feature` or `shop`. The type decides which template a new note starts from, and which
folder it goes in.

## The folders of a new world

Places nest. The rest goes by type.

```tree
My World/
  Places/
    Northlands/                  a landmass
      Nations/  Regions/  Landmarks/  Natural Features/
      Settlements/
        Elford.md                a town with nothing in it yet
        Port Ash/                a town with its own folder
          Port Ash.md
          Districts/
          Buildings/             the town's shops too
  Characters/NPCs/Northlands/
  Groups/
  World Lore/                    Creatures, Items, Shops, Gods...
  Maps/World/  Maps/Cities/
  Campaigns/
```

What the note says decides the rest. A building goes with its `settlement`, a town with its `landmass` or `nation`, and
an NPC with its `location`. A place that says nothing goes straight under `Places`.

## Move an older world to these folders

Nothing moves until you say so.

1. Close Obsidian.
2. Open **Settings → Obsidian vault → Reorganize vault...**.
3. In *Folders by type*, pick the old folder or the new one for each type. New notes follow it at once.
4. In *What moves*, look through the list and untick what should stay.
5. Move them. The links and maps are updated, and the same window can undo the whole move.

## Permanent IDs

The app offers to give each note a property such as `dnd-id: k7m2q9x4`. With it, your maps still find a note after you
rename or move it in Obsidian. Each note is copied to a backup first, and later notes get theirs by themselves. Leave the
property as it is. If you put it off, **Settings → Vault health** has the button.

## Vault health

**Settings → Vault health → Check vault** lists notes that don't match their template, missing tags, broken links, notes
with the same name or ID, and links that still use an old name. *Fix* only adds what's missing, after a backup.
