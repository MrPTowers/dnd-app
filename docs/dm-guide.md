# DM guide

How to run a campaign with DnD Toolbox, task by task. For what players see, send them the
[player guide](player-guide.md).

The app works on its own, but it's built around an [Obsidian](https://obsidian.md) vault: your notes stay plain
Markdown files, and the app reads them and writes its own data next to them. Nothing goes to a server unless you
turn on sharing (see [Player pages](#player-pages)).

- [First run](#first-run)
- [Your vault and campaigns](#your-vault-and-campaigns)
- [The party](#the-party)
- [Preparing and running a session](#preparing-and-running-a-session)
- [Combat](#combat)
- [The world](#the-world)
- [Music and ambience](#music-and-ambience)
- [Player pages](#player-pages)
- [TaleSpire](#talespire)
- [Backups and undo](#backups-and-undo)
- [Moving or sharing a campaign](#moving-or-sharing-a-campaign)
- [Updates, settings and shortcuts](#updates-settings-and-shortcuts)

## First run

1. **Download the rules data.** **Settings → 5etools data → Download** fetches the monsters, spells, items and
   rules from [5etools](https://5e.tools) (about 26 MB). The project doesn't include this data. The app checks for
   changes once a week and downloads only the files that changed. If you already have a 5etools copy, point the app
   at its `data/` folder instead.
2. **Connect your vault.** On the **Campaign** page, pick your Obsidian vault. The app lists the vaults Obsidian
   knows about; you can also type or browse to the folder.
3. **Open or make a campaign.** Pick one under *Choose a campaign*, link any folder of the vault as a campaign, or use
   **New campaign** (see below).
4. **Add the party.** On the **Characters** page, import from D&D Beyond or make new characters (see
   [The party](#the-party)).

Press **Ctrl+K** at any time for the command palette (pages, commands, notes, characters and Reference entries), and
**F1** for every keyboard shortcut.

## Your vault and campaigns

A campaign is a folder in the vault. The app keeps its own data in a `DnD Toolbox` folder inside it, as notes and
files you can read in Obsidian:

```
My World/                        shared world notes: NPCs, places, groups, Music, Calendar...
  Campaigns/
    The Drowned Bell/            a campaign
      Session Prep.md            tonight's plan (scenes, hooks)
      Quests.md                  the quest log
      Sessions/                  session notes
      PCs/                       the player characters' notes
      DnD Toolbox/
        Campaign.md              marks the folder as a campaign; its settings
        Characters/<Name>.json   one file per character
        Encounters/<Name>.md     saved encounters
        Loot Log.md, Handouts.json, Party stash.json, ...
```

- **One world, several campaigns.** Notes outside the campaign folders belong to the whole world and every campaign
  sees them. **New campaign...** (at the end of the *Switch campaign* list) makes a campaign next to your others with
  the usual folders, and can copy the current campaign's settings and some of its characters.
- **Typed notes.** The app recognizes notes by their tags: `npc`, `pc`, `settlement`, `place`, `group`, and session
  notes (with `date`, `group` and `session` properties). Where your vault has a `Templates` folder, new session notes
  and **New note** on the Notes page start from your templates.
- **Vault health.** **Settings → Vault health → Check vault** lists notes that don't match their templates, missing
  tags, broken links, notes with the same name, and leftover template text. *Fix* only adds what's missing, after
  backing up the note.
- The app never deletes your notes. It writes to its own `DnD Toolbox` folders, and to other notes only when you ask
  it to (a session note, a recap, a quest, a calendar event...).

## The party

Each character is a file in `DnD Toolbox/Characters/`. The **Characters** page shows their sheets.

- **Import from D&D Beyond:** paste the character's link (set it to Public in D&D Beyond first) or pick a saved
  JSON export. The import happens once; after that the app's copy is the character.
- **New character:** makes an empty slot with your rules (edition, starting level, ability score methods, allowed
  books and homebrew). The player then builds the character step by step on their player page, and you see each
  choice in the app.
- **The sheet:** hit points with damage and healing, ability scores, saves and skills (click any of them to roll),
  and tabs for actions, spells, inventory, features and notes. Spells show their full text and **Cast** spends a slot.
  Short and long rests restore what they should. The pencil makes everything editable; changes save by themselves.
  Rolls go to the roll history.
- **Player changes:** what players change on their pages shows under *Player changes* on the sheet, each with Undo.
- **Party overview** at the top of the list: everyone's HP, AC, conditions, passive scores and languages on one card.
  **Add party to encounter** puts them in the tracker, and from then on HP, conditions and death saves stay in step
  between the tracker, the sheets and the players' pages.
- **Party stash:** shared items and coins the whole party can see and use.

![Characters page](screenshots/characters.png)

## Preparing and running a session

### Before the session

Plan in the campaign's `Session Prep.md`. The **last** section is tonight's; inside it, each scene is a
`## Scene:` heading with optional key lines:

```markdown
# Session 3

The bell's crate is gone. [[Harbormaster Quell]] says it never landed.

- [ ] Let Wren read the drowned letter again

## Scene: Smugglers in the warehouse
Encounter: Warehouse smugglers
Music: Battle
Ambience: Busy tavern
Loot: Hoard CR 0-4
Tidewardens unloading the bell crate. [[Captain Ysolde Marr]] is with them.
```

`Encounter:` names a saved encounter, `Music:` a track or mood from your Music note, `Ambience:` an ambience preset
(see [Music and ambience](#music-and-ambience)), and `Loot:` what to roll or hand out. Everything else is the scene's
notes; `[[links]]` in them are its NPCs, places and handouts. The **Session** page's Scenes card adds, edits and
reorders scenes for you, and `Status: done` marks one played.

### At the table

- **Home** shows tonight at a glance: the session timer, the current scene with its music and ambience, the party's
  hit points, quick dice and quests. **Done, next scene** moves on.
- **Session** has the prep, the planned NPCs and places (from the scenes' links, plus anything you pin), open hooks,
  and **Run** mode, which steps through the scenes with their encounter, music and linked notes one click away.
- **New session note** starts today's note (from your template). **Write to session note** adds what you type;
  the app also logs battles, treasure, journeys and in-game time there.
- **Previously on** drafts a recap from the last session note for you to edit and save.

![Session page](screenshots/session.png)

## Combat

The **Encounter** page tracks initiative, turns and rounds, hit points, conditions with durations, concentration,
death saves, legendary and lair actions, and a combat log.

- **Add monster...** picks from the 5etools bestiary (and your homebrew); **Add party** brings in the characters.
- **Setups...** keeps encounters planned ahead, for this campaign or for the whole world. A scene's `Encounter:`
  line loads one.
- **Difficulty** shows the fight against the party's levels (2014 or 2024 rules).
- **Battle map:** a grid map with tokens, fog and measuring, shown to players in the Player View.
- **Player View** (the screen icon in the top bar): a window for a TV or second monitor with the initiative order
  and health descriptors instead of hit points. Right-click an image in a note to show it as a handout.
- Players' pages chime when their turn comes, and you can whisper to one player privately.

![Encounter tracker](screenshots/encounter.png)

## The world

- **Notes** reads and edits your vault, with `[[links]]`, callouts, tables, images, Fantasy Statblocks and backlinks.
- **World** has generators (random encounters, weather, names, hooks, rumors, wild magic, trinkets), travel and
  downtime, the **Calendar** (from a `Calendar` note with a `## Months` numbered list) with events and the
  campaign's in-game date, the world **Timeline**, and your **Maps** with markers and routes.
- **Tables** rolls on tables from your vault, 5etools and your own.
- **Reference** browses the 5etools rules: spells, items, monsters, conditions, classes, feats and the books.
  **Homebrew** makes your own monsters, items, spells, classes and more; **Settings → Homebrew** downloads from the
  public 5etools homebrew collection.
- **Quick Tools:** dice roller with macros, DCs, ability scores, names, NPCs, loot, shops, TaleSpire slabs, music
  and the NPC relationship graph.

![Reference browser](screenshots/reference.png)

## Music and ambience

The Music tab (in Quick Tools) has two parts.

**Tracks for your music bot or player.** List your music in a note called `Music`: top headings are groups, smaller
headings are moods, and each track is a numbered item with its link on the next line:

```markdown
# Battle

###### Fast

1. Boarding Party: drums and brass
    - https://www.youtube.com/watch?v=...
```

Click a track to copy its link; with a bot command set in **Settings → Music** (say `/play`), it copies
`/play <link>` ready to paste into Discord. **▶** opens it on this PC instead. The track shows in the status bar
under *Now playing*, with Next and Shuffle. When combat starts, a legendary creature joins, or a scene with music
begins, a notice offers the right mood in one click; nothing plays on its own.

**Ambience on this PC.** Put sound files (wav, mp3, flac or ogg) in an `Audio` folder in your vault; subfolders become
groups (`Audio/Weather/rain.ogg`). Click a sound to fade it in, and mix several, each with its own volume, under a
master volume.

- **Presets:** **Save mix...** stores what's playing in an `Ambience Presets` note beside the Music note. Click a
  preset to crossfade to it. A scene's `Ambience:` line names one, and starting the scene offers it.
- **Stingers:** files in `Audio/Stingers` are buttons that play once over the ambience (thunder, a door slam).

![Music and ambience](screenshots/music.png)

## Player pages

Each character has a private **player link** (the link icon on the sheet): a web page with that character's sheet,
for the player's phone or laptop. Players roll from it, change their hit points, slots, inventory and notes, build and
level up their character, and see the initiative order, your handouts and the quest board. Their own sheet is the
only one they can change. See the [player guide](player-guide.md).

There are three ways to reach the pages:

| | Works | Setup |
| --- | --- | --- |
| **On the network** | Same Wi-Fi, while the app is open | **Share on the network** (Home, or the Player View's sharing). Off until you switch it on. |
| **Over the internet** | Anywhere, while the app is open and sharing | **Also share over the internet**: a free Cloudflare quick tunnel, no account. The app asks before downloading Cloudflare's `cloudflared` tool. The link changes each time. |
| **Player pages anywhere** | Anywhere, any time, even with the app closed | **Settings → Player pages anywhere**: paste a Cloudflare API token once (a free account, the "Edit Cloudflare Workers" template). The app sets up a small Worker on your own account. Links stay the same. |

With *Player pages anywhere*, players' edits and rolls made while your app is closed wait in the Worker, and the app
takes them in the next time you open the campaign. Image handouts and the battle map stay on the network page.

**Invite players** (under the Characters list) gives one code, link and QR code for the whole campaign, instead of a
link per sheet. Players type their name, pick a character or choose to build a new one, and ask to join; you accept
them in the app. **Reset the link** on a sheet turns an old link off.

## TaleSpire

- **DM Symbiote:** **Settings → TaleSpire Symbiote → Install in TaleSpire**. In TaleSpire it pairs with the app,
  follows TaleSpire's initiative while the app keeps the hit points, shows the selected mini's stat block with attack
  buttons that roll TaleSpire dice, and sends every roll on the board to the roll history. It also shows the in-game
  date and the turn clock.
- **Player Symbiote:** hand players the `DnD-Toolbox-Player-Symbiote` zip from the release page. They paste their
  player link once; their page opens inside TaleSpire and its rolls land in TaleSpire's dice tray.
- **Slabs** (Quick Tools) is a library of TaleSpire builds to copy into the game.

## Backups and undo

- Your notes are plain files: keep the vault backed up the way you already do (Obsidian Sync, a synced folder, git).
- The app keeps earlier versions of every file it saves: characters, encounters, homebrew, notes you edit in it, your
  settings (never the Cloudflare token). At most one every 5 minutes, and always one before something is deleted,
  restored, imported or fixed.
- Once a day it also backs up all of its data, session notes, timelines and calendars, for every campaign in the vault,
  with the changes you made in Obsidian. Everything stays for 30 days, then one a week for 6 months.
- **Settings → Backups → Browse backups** shows them **by day** or **by file**, with what's different from now. Restore
  a whole day, only the files you tick, or one version of one file. **Undo** (or **Ctrl+Z**) takes a restore back.
- The backups are in a folder outside your vault, so Obsidian doesn't sync them. **Change** moves them, for example to
  another drive; don't share one folder between two computers. They take at most 1 GB, which you can change: when it's
  full, the oldest go first. **Backups stopped** in the status bar means the folder can't be reached.
- Other notes in your vault aren't in the daily backup: back up the vault itself too.
- Deleting something in the app shows a notice with **Undo**, and **Ctrl+Z** brings it back.
- Your settings and the window layout are in `%APPDATA%\dnd-app\` (Windows) or `~/.config/dnd-app/` (Linux).

## Moving or sharing a campaign

**Settings → Move or share a campaign** packs campaigns into one zip and brings them back in.

- **To my other computer** takes everything: the campaign's folder, every world note it links to (and the ones those
  link to), their pictures, the world's homebrew, timeline and tables, your settings, and the players' links, which keep
  working. Treat that zip like a password, and delete it once it's imported. Your Cloudflare token never goes in.
- **For a co-DM** takes one campaign and its world, without players' links, the invite code, keys or your settings. Your
  notes and whispers are in it.
- The `Audio` folder is a checkbox, since it can be large. Notes of your other campaigns are always left out.
- **Import** lists every file first. Files that are the same are skipped; for each one that's different, keep yours,
  replace it, or keep both. Without a vault yet, pick one, or an empty folder that becomes one. Replaced files are
  backed up, and **Undo import** puts everything back.
- After a move, pause the campaign's syncing on the old computer (the export offers it): two computers syncing one
  campaign take players' changes from each other.

## Updates, settings and shortcuts

- Release builds check GitHub for a new version once a day (**Settings → About** turns it off or checks now).
  **Update available** in the status bar shows the changes and installs them; the new version starts with the app's
  next restart.
- **Settings → Appearance** has themes, text size, colorblind-safe colors and reduced motion.
- Any page can pop out into its own window, or go side by side in **Workspace** mode (`Ctrl+Shift+W`).
  `Ctrl+1`–`Ctrl+9` jump between pages; **Settings → Keyboard shortcuts** changes the keys.
