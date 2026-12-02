# TaleSpire Symbiotes: what they can and can't do (December 2026)

This answers the open questions behind the Symbiote ideas in [ideas-2026-12.md](ideas-2026-12.md) (part 2). It's based on the official docs: Symbiote API 0.1 and Manifest v1 (neither page is dated). The embedded browser is Chromium 111.

## Short answers

| Question | Answer |
| --- | --- |
| Can a Symbiote **read** creatures? | Yes. Selected creatures, unique creatures, party and owned minis, and `getMoreInfo` (HP, the 8 stats, names, states). The GM sees everything; players see only what the TaleSpire UI shows them. |
| Can it **change** a creature's HP or stats? | **No.** The FAQ: "Not yet ... Symbiotes can't do anything that gets saved to the board." `createBlueprint` only makes a `talespire://` link for a *new* mini. |
| Can it read **initiative**? | Read only: `initiative.getQueue()` and the `initiativeUpdated` event. There's nothing to set or reorder it. |
| Can it **roll dice**? | Yes. `dice.putDiceInTray` takes richer roll strings than the URL links (`d8+5d6+2d4+2/d20+7`), and `dice.onRollResults` delivers the results. |
| Can it talk to **other players' copies**? | Yes, between copies of the **same** Symbiote (same interop ID): `sync.send` to a client, to `"board"` or to `"gms"`, and `sync.multiSend` to up to 20 clients. Messages are limited to **1 kB** (about 500 characters). |
| Can **two different** Symbiotes talk? | **No.** "The Symbiotes API doesn't allow for direct communication between two Symbiotes with different interop IDs." |
| Can it reach the app on **localhost**? | **Not documented.** The API has no fetch function, and the manifest has no network capability (only `playAudio` and `runInBackground`). The page is ordinary Chromium, so `fetch()` may work, especially from a local-file entry point. **This needs a test in TaleSpire** (see below). |
| Storage? | `TS.localStorage` global and per-campaign blobs, up to 5 MB each. |
| Chat? | `chat.send` to the GMs, the board or the campaign, up to 400 characters, and `chat.sendAsCreature`. |

## What this means for each idea

1. **Roll in TaleSpire** (built in 0.18.1): dice links are enough. A Symbiote could later roll formulas the links can't take (several groups like `d20+7/2d6+4`) and report results back.
2. **Two-way HP and initiative (idea 5, two-way): not possible today.** The API can't change minis or the initiative list. Keep tracking HP in TaleSpire, or in the app, but not both automatically.
3. **Import TaleSpire's initiative and HP into the app (idea 5, import): possible on the TaleSpire side.** A DM Symbiote can read the queue, HP and stats and watch `creatureHpChanged` and `initiativeUpdated`. The open question is getting that data **into the app**: it needs the Symbiote to reach the app's local server (the localhost test below). Without that, the fallback is a "copy as text" button in the Symbiote that the app pastes in.
4. **DM Symbiote showing the app's stat blocks (idea 4):** this needs the same localhost access, in the other direction (Symbiote reads from the app). If the test fails, the Symbiote would have to bundle the data, and 5etools licensing makes that a no.
5. **TaleSpire rolls in the session log (idea 6):** a Symbiote receives `rollResults` for rolls it can see. Getting them into the app again depends on localhost access, with chat or clipboard as the fallback.
6. **Player Symbiote (players' part 1): partly possible.** One Symbiote with a DM mode and a player mode can use `sync` to push the initiative order, health descriptors and short text handouts to the players' copies. Images don't fit in 1 kB, so image handouts would need a hosted URL, which goes against "nothing needs hosting". Two separate Symbiotes (DM and player) can't talk, so it must be one Symbiote.
7. **Rules and spell cards for players:** possible as a Symbiote, but shipping 5etools data to players is the licensing question, not a technical one.

## The test that decides the rest (needs you and TaleSpire)

The test Symbiote is in [tools/talespire-symbiote-test](../tools/talespire-symbiote-test): a manifest and one HTML page that calls `fetch("<Player View address>state.json")` against the app's sharing server and shows whether it worked. The server answers `state.json` with `Access-Control-Allow-Origin: *` (since 0.22.1), so an ordinary browser rule (CORS) doesn't block it; only TaleSpire itself could.

How to run it:
1. Copy the `talespire-symbiote-test` folder into `%AppData%\..\LocalLow\BouncyRock Entertainment\TaleSpire\Symbiotes\` (the "Open Symbiotes Directory" button in TaleSpire's Symbiotes panel opens it). TaleSpire picks up new folders without a restart.
2. In TaleSpire's settings, turn Symbiotes on.
3. In DnD Toolbox, open the Player View, turn on "Share the Player View with phones and laptops" and copy the address. Starting an encounter gives the test something to show.
4. In TaleSpire, open "DnD Toolbox connection test" from the Symbiotes panel, paste the address and press Test. Try both the address as shown (the network IP) and with the IP replaced by `localhost`.
5. Report the result on issue #126: green "It works" or red "It failed" plus the error text.

What the result means:
- **If it works:** import from TaleSpire, the DM Symbiote and rolls in the session log are all buildable.
- **If it fails:** those ideas fall back to copy and paste through the clipboard, or are dropped.

## The DnD Toolbox Symbiote (0.22.4 on)

The test passed (the Symbiote read the app in 10 ms), so the app ships a real Symbiote in `assets/talespire-symbiote`:
- **Install:** Settings > TaleSpire Symbiote > Install in TaleSpire (Windows) copies it into TaleSpire's Symbiotes folder as "DnD Toolbox". Or copy the folder by hand ("Show the Symbiote folder"). Reinstall after updating the app.
- **Connect:** tick "Connect to the Symbiote this session" (it's per session), open DnD Toolbox from TaleSpire's Symbiotes panel and paste the pairing code once. The Symbiote remembers it.
- **Security:** the link listens on 127.0.0.1 only (ports 8670-8689), so other devices can't reach it. Every request needs the pairing code in its path, so websites and other programs on this computer can't use it either. A new code can be made in Settings.
- **Follow TaleSpire (0.22.5):** with the Symbiote connected, tick "Follow TaleSpire" on the Encounter page. TaleSpire's initiative list then sets the order and whose turn it is; the app's turn buttons lock. HP, conditions and everything else stay in the app. New minis become combatants: player-owned minis match the campaign's party by name (others show "HP in TaleSpire"); the rest match a monster by name ("Goblin 2" -> Goblin), with HP from the app's monster. Unknown names get "Pick monster" (on the Encounter page or in the Symbiote), remembered per name. Creatures that are only in the app stay at the end.
- **Creature tab (0.22.6):** the mini selected in TaleSpire (else whoever's turn it is), with the app's stat block. Attack buttons roll hit and damage together in TaleSpire's tray (or just one with Hit / Dmg), and any dice in the text roll too. Damage (with a type, so resistances apply), healing, temporary HP, conditions, concentration (and its checks) and death saves can be changed from the Symbiote. When a creature drops to 0 HP in the app, a banner asks you to remove or mark its mini.
- **Rolls tab (0.22.7):** every roll on the board that TaleSpire reports (yours and players', with who rolled) goes into the app's roll history, and into the combat log while combat runs. Rolls sent from the app fill in their "Sent to TaleSpire" entry with the result. Hidden GM rolls stay in the history only. A roll taken back out of the tray is removed. Rolls made while the app is unreachable are sent when it's back.
- **Player Symbiote (0.26.4):** `assets/talespire-player-symbiote` ("DnD Toolbox Player"), released as its own zip for players. It keeps the player's link (`/c/<token>/`) in TaleSpire's storage and shows the player page in a full-size iframe with `?symbiote=1`. In that mode, a roll's reply from the server carries the TaleSpire dice string, and the page asks the Symbiote for it with `postMessage({type: "dnd-toolbox-roll", name, dice, note})`. The Symbiote only accepts messages from the link's own address, and calls `TS.dice.putDiceInTray`. Formulas TaleSpire can't roll (keep/drop and so on) are rolled in the app instead. This replaces the dice-pack idea (#142).
- **Protocol:** `GET /symbiote/<code>/state` returns the app's state as JSON. `POST /symbiote/<code>/event` sends one `{"type": ...}` event, as `text/plain` so the browser needs no preflight.

## Sources
- [Symbiote API 0.1](https://symbiote-docs.talespire.com/api_doc_v0_1.md.html)
- [Manifest v1](https://symbiote-docs.talespire.com/manifest_doc_v1.html)
- [Symbiotes documentation](https://symbiote-docs.talespire.com/)
- [TaleSpire Dev Log 381](https://bouncyrock.com/news/articles/talespire-dev-log-381)
- Third-party projects that hit the same limits: [cfg-talespire-symbiote](https://github.com/Crit-Fumble/cfg-talespire-symbiote) (initiative sync, issue 8; blueprint links, issue 21)
