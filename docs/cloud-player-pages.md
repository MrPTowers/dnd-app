# Player pages in the cloud (0.26.5)

Players can open and edit their sheets while the DM's app is closed. The pages live in a
Cloudflare Worker on the DM's own free account. The app deploys and updates it; nothing is hosted
by the project.

## Pieces
- `assets/cloud/worker.mjs`: the Worker. Each campaign is one SQLite-backed Durable Object, at
  `/p/<campaign key>/`. Tests: `tests/cloud/worker_test.mjs` (run by ctest when Node is installed).
- `src/core/cloud_sync.*`: what the app sends and reads, and the upload metadata.
- `src/core/http_client.*`: HTTPS requests through the system curl. Headers and bodies go
  through temporary files, so the token never appears on a command line.
- `src/ui/cloud_sync.*`: the setup in Settings, plus two background threads per open campaign
  (push and pull).

## Setup (Settings > Player pages anywhere)
1. `GET /accounts`: the token's first account.
2. `GET /accounts/{id}/workers/subdomain`: the workers.dev subdomain, made with `PUT` if missing.
3. `PUT /accounts/{id}/workers/scripts/dnd-toolbox`: multipart with `metadata` (ES module, the
   `PARTY` Durable Object binding, the `SYNC_KEY` secret, and the `new_sqlite_classes` migration
   on the first deploy) and `worker.mjs`. If Cloudflare rejects the migration because the class
   already exists, it's sent again without it.
4. `POST .../scripts/dnd-toolbox/subdomain` `{"enabled":true}`. If this fails, the app tells the
   DM to turn on workers.dev in the dashboard.
5. Wait for `https://dnd-toolbox.<sub>.workers.dev/api/version` to answer.

When the bundled Worker's `VERSION` is newer than the deployed one, the app deploys again once
per run.

## Protocol
- Players' pages: `/p/<key>/c/<token>/` (own sheet editable) and `/p/<key>/v/<code>/`
  (all read-only). `live.json?v=` holds the request for up to 20 s until something changes.
  `POST .../action` is the same action format as the network page. `/c/<token>/levelup.json`
  is the class and spell data for Level up (`core/level_up.h`), and `.../portraits.json` the
  characters' portraits as `data:` URLs by name.
- App (`X-Sync-Key` header):
  - `POST /p/<key>/api/push` with `{applied, members, feed, view, page, code, levelUp, portraits}`. Only sent
    when something changed. `page` and `levelUp` (a few hundred KB) are sent until a push carrying
    them succeeds, then only when they change.
  - `POST /p/<key>/api/pull` with `{ack, after, wait}`. Returns the actions after `after`, waiting
    up to 20 s for one. `ack` lets the Worker forget actions the app has applied.
- While the app is connected (a pull waiting, or a request in the last 30 s), actions are only
  queued. Once it's away, the Worker applies them itself with a JavaScript copy of
  `applyPlayerAction` and rolls dice (sums, keep/drop). It marks them `offline` with the
  `rolled` text. When the app returns it applies them with the C++ rules, skips the rolls, and
  pushes. The Worker then shows offline actions newer than `applied` on top of the pushed sheets.
  Queued actions the app never collected are applied by the Worker once the app is away.

## Limits
- Image handouts and the journey map stay on the network page (no images in the cloud).
- Free plan: 100,000 Worker requests a day, and Durable Object limits of the same order. Long
  polling keeps a party well under that.
