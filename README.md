# DnD Toolbox

A desktop app for Dungeon Masters that runs a D&D 5e campaign from your [Obsidian](https://obsidian.md) vault: character
sheets, sessions and scenes, an encounter tracker with a battle map, the 5etools rules, your world's calendar, maps
and timeline, music and ambience, and a page for each player on their phone, on the network or anywhere.

Windows and Linux. Nothing is hosted for you: your notes stay plain Markdown files in your vault.

| Home | Encounter |
| :---: | :---: |
| ![Home](docs/screenshots/home.png) | ![Encounter tracker](docs/screenshots/encounter.png) |
| **Characters** | **Session** |
| ![Character sheet](docs/screenshots/characters.png) | ![Session page](docs/screenshots/session.png) |
| **Music and ambience** | **A player's page** |
| ![Music and ambience](docs/screenshots/music.png) | <img src="docs/screenshots/player-page.png" alt="A player page on a phone" width="260"> |

## Download

From the [latest release](https://github.com/MrPTowers/dnd-app/releases/latest):
- **Windows:** `DnD-Toolbox-<version>-windows-setup.exe` installs for your user (no admin) with a Start menu entry
  and an optional desktop shortcut. Or take the `windows-portable.zip`, unzip it anywhere and run `DND-App.exe`.
  Windows may warn about an unknown publisher the first time (the builds aren't code-signed): **More info → Run
  anyway**.
- **Linux:** the `x86_64.AppImage` (make it executable and run it).

The app keeps itself up to date.

## First steps

1. **Settings → 5etools data → Download** gets the monsters, spells, items and rules (about 26 MB from
   [5etools](https://5e.tools); not included with the app).
2. On the **Campaign** page, connect your Obsidian vault and open a campaign folder, or make a new one.
3. On the **Characters** page, import your players' characters from D&D Beyond or make new ones they build
   themselves.
4. Plan tonight in the campaign's `Session Prep` note, then run it from **Home** and the **Session** page.
5. Hand out player links, or **Share on the network**, so players have their sheets at the table.

## Guides

- **[Help site](https://mrptowers.github.io/dnd-app/):** every help page, with a search. The app has the same pages: press **F1**.
- **[DM guide](docs/dm-guide.md):** the vault and campaigns, the party, sessions and scenes, combat, the world,
  music and ambience, player pages and the cloud, TaleSpire, backups.
- **[Player guide](docs/help/player-guide.md):** for your players: the link, the sheet, rolling, installing the page, the
  TaleSpire Symbiote.
- **[Building](docs/building.md):** building from source, tests, screenshots and releases.
- [What's new](CHANGELOG.md), also in the app under Settings → About.

## What's inside

- **Play:** Home (tonight at a glance), Campaign, Characters (full sheets, D&D Beyond import, builder, level up,
  party stash), Session (prep, scenes, recaps, quests).
- **World:** Notes (your vault, with links and backlinks), World (generators, travel, downtime, calendar, timeline,
  maps), Tables.
- **Tools:** Reference (5etools spells, items, monsters, rules and books, 2014 and 2024), Homebrew, Encounter
  (initiative, conditions, difficulty, battle map, Player View), Quick Tools (dice, DCs, ability scores, names, NPCs,
  loot, shops, TaleSpire slabs, music and ambience, the NPC graph).
- **Players:** a page per character, live on the network, over a quick internet link, or any time through your own
  free Cloudflare Worker; installable as an app; a TaleSpire Symbiote for the DM and one for players.

## Third-party assets

- Fonts: [Inter](https://rsms.me/inter/) (regular, bold, italic, bold italic) and [Cinzel](https://fonts.google.com/specimen/Cinzel) (SIL Open Font License),
  and for names on world maps IM Fell English, Cinzel Decorative, Metamorphous, Uncial Antiqua, MedievalSharp, Almendra,
  Pirata One, Fondamento, Macondo and Trade Winds (SIL Open Font License),
  [Font Awesome Free](https://fontawesome.com) solid icons (SIL OFL); licences in `assets/fonts/licenses/`.
- `external/IconFontCppHeaders` (zlib), `external/stb/stb_image.h`, `stb_image_write.h` and `stb_vorbis.c` (public domain / MIT),
  `external/miniaudio` ([miniaudio](https://miniaud.io) 0.11.21, public domain / MIT-0) for the ambience mixer,
  `external/portable-file-dialogs` (WTFPL), `external/qrcodegen` (Nayuki QR Code generator, MIT), and
  [libwebp](https://chromium.googlesource.com/webm/libwebp) (BSD 3-clause, fetched at build time) for WebP pictures.

User settings and the window layout are stored in `~/.config/dnd-app/` (Linux), `%APPDATA%\dnd-app\` (Windows)
or `~/Library/Application Support/dnd-app/` (macOS). `assets/config/app.conf` only provides defaults.
