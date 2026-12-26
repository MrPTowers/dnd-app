# Plan: first-run guide and help (#228)

Branch `wip/228-first-run`, on top of `wip/notes-and-folders`. Released after 1.1.0 and the epics before it.

## Decided with the user
Earlier: the four steps (vault and world, 5etools data, campaign and characters, player pages), each can be skipped and
reopened from Settings; help pages in the app; the same pages on GitHub Pages.

Asked when this started:
- **Setup** fills the app's window, with the list of steps on the left.
- **People with a vault connected** never see it by itself. It's in Settings, and What's new mentions it.
- **No vault:** the New vault form (#528) is part of step 1. It says that Obsidian is free and optional, with a link.
- **Skipped steps:** a "Finish setting up" card on Home until it's done or dismissed.
- **Player pages:** "On my network" (link and QR code, no account) or "Anywhere" (Cloudflare in small steps with pictures).
- **Help** opens in a panel at the right, beside the page; it can pop out into its own window.
- **A ? on every page and F1** open the help for that page. The shortcut list becomes a help page. Ctrl+K finds help.
- **Text:** the DM guide is split into a short page per topic, plus how-tos. The app and the site show the same files.
- **Tour:** 6 to 8 highlights in the app, offered when the setup ends, started again from Help.
- **Site:** looks like the app, light or dark with the reader's system, page list and search. Updated with each release.
- **Players:** their guide is a section of the site, and the player page gets a small ? that links to it.

## How
- **Files:** `docs/help/*.md`, with a small header (title, order, section, the app pages it belongs to). Only this folder
  goes on the site: the roadmap, ideas and build notes in `docs/` don't. `docs/dm-guide.md` and `docs/player-guide.md`
  stay as short lists of links, so old links still work.
- **In the app:** the pages and their pictures are compiled in, like the player page, so help works offline. Drawn with
  `RenderMarkdown`. The shortcut page is made from the live list, since keys can be changed.
- **Checks:** a test that every app page has a help page, and that no link or picture in the help is broken.
- **Setup** uses the forms and code there are: the vault list, New vault, New world, New campaign, the 5etools download,
  the D&D Beyond import, New character, sharing on the network, the cloud setup and the invite.
- **Site:** one script in `scripts/` turns the same files into plain HTML, run by a job in the release workflow.
- **Cloudflare pictures** are drawn, not screenshots: their site changes, and screenshots would show an account.

## Order
1. Help pages: the text split up, the panel, ?, F1 and Ctrl+K. *Show the user.*
2. Setup: the window and steps 1 to 3. *Show the user.*
3. Setup step 4 (network and Cloudflare), the card on Home, the buttons in Settings. *Show the user.*
4. The tour. *Show the user.*
5. The site, and the ? on the player page. *Show the user pictures; they turn on GitHub Pages once.*
6. Checks: overflow on every page and size, first start on an empty computer, README links.

## Progress
- **1, built and tested:** 24 pages in `docs/help/`, `core/help` (reading, search, which page covers which app page),
  `ui/help_panel`, `cmake/embed_help.cmake`. F1 is now "Help for this page"; "List of shortcuts" has no key of its own and
  opens the help page. The guides in `docs/` are lists of links. `scripts/check_overflow.sh` checks the help too (`ONLY=help`).
- **2, built and tested:** `ui/setup_window` (vault and world, rules data, campaign and characters). Settings key `setup`:
  empty = never seen, `open` = closed halfway (comes back at the first step not done), `later`, `done`. The Note IDs question
  waits until the setup is closed and a campaign is open. `--show setup:N`, `ONLY=setup scripts/check_overflow.sh`,
  `DND_5ETOOLS_SERVER` (tests: a stand-in for GitHub).
- **3, built and tested:** setup step 4 (network, or Cloudflare with `ui/cloud_guide`'s drawn pages), the invite in it,
  "Finish setting up" on Home, "Setup and help" in Settings, "Show me how" in Player pages anywhere. Settings key
  `shared_pages`. `--show setup-cloud:N`.
- **4, built and tested:** `ui/tour` (8 stops; places say what they are with `TourTarget`), `core/tour` puts the bubble
  beside its target. Offered when the first setup ends; again from Help's list, Settings and Ctrl+K. `--show tour[:N]`.
- **5, built and tested:** `scripts/make_help_site.py` (stops at a broken link; CI runs it), `.github/workflows/site.yml`
  (runs on main, started by the release workflow: Pages takes nothing from a tag), the ? beside Aa on the player page and a
  link on the join page. `shortcuts.md` has the default keys; a test keeps them the same as the app's. The user sets the
  repository's Settings, Pages, Source to GitHub Actions; the site is there once `site.yml` has run from main.
- **6, done:** no overflow on any page at 1400x900, 1100x760 and 820x600, at 100% and 150%. In a narrow window or a large
  zoom the sidebar goes to icons by itself (`SidebarCollapsed()`), the top bar leaves out two buttons, and the status bar
  the settings folder. First start on an empty computer clicked through. `scripts/make_screenshots.sh` took the pictures in
  `docs/screenshots` again; **run it once more after the version bump**, they show the version. README links checked.
- **To release:** after 1.1.0 and the epics before it. Then changelog (What's new mentions the setup, the help and the
  tour), version, and `wip/` removed.
