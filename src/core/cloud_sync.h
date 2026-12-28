#pragma once

// Player pages in the cloud: a Cloudflare Worker (assets/cloud/worker.mjs) on the DM's own free
// account keeps each campaign's sheets, so players can open and edit them while the app is closed.
// This file has the pure parts: what the app sends and reads, and the deploy request's metadata.

#include "core/lan_server.h"

#include <optional>
#include <string>
#include <vector>

namespace dnd {

// The Worker's script name, and so its address: https://dnd-toolbox.<subdomain>.workers.dev/
inline constexpr const char* kCloudWorkerName = "dnd-toolbox";
std::string cloudWorkerUrl(const std::string& subdomain);

// The VERSION the Worker source declares ("export const VERSION = 3;"), 0 if none.
int cloudWorkerVersion(const std::string& source);

// The upload metadata: an ES module with the campaigns' Durable Object and the app's sync key.
// `withMigration` creates the Durable Object class (first deploy only).
std::string cloudWorkerMetadata(const std::string& syncKey, bool withMigration);

// Random letters and digits for keys and codes.
std::string newCloudKey(std::size_t length);

// The campaigns' keys as the settings keep them (Settings::cloudCampaigns): {"<folder>": {"key","code","paused"}}.
// Paused: this computer leaves the campaign's pages to another one (#405).
bool cloudCampaignPaused(const std::string& campaigns, const std::string& folder);
std::string withCloudCampaignPaused(const std::string& campaigns, const std::string& folder, bool paused);
std::vector<std::string> pausedCloudCampaigns(const std::string& campaigns);
// Only these folders' keys, none paused (for an export); and an export's keys brought in over the ones here.
std::string cloudCampaignsOf(const std::string& campaigns, const std::vector<std::string>& folders);
std::string mergeCloudCampaigns(const std::string& campaigns, const std::string& incoming);

// What the app pushes. Sheets, feed, view, page and code are sent only when set.
struct CloudPush {
    long long applied = 0;                         // the last player action already in the sheets
    std::optional<std::vector<PartySheet>> party;  // ownerJson/publicJson are JSON texts
    std::optional<std::string> feedJson, viewJson; // JSON texts
    std::optional<std::string> page, code;         // the player page (HTML), the shared page's code
    std::optional<std::string> levelUpJson;        // core/level_up.h (sent when it changed)
    std::optional<std::string> portraitsJson;      // portraitsJson() (sent when it changed)
    std::optional<std::string> inviteJson;         // core/invite.h invitePageJson() ("" = invites off)
    std::optional<std::string> joinPage;           // the join page (HTML), sent with the page
    std::optional<std::string> icon;               // the page's home-screen icon (PNG, base64), sent with the page
    std::optional<std::string> backgroundsJson;    // the bundled sheet backgrounds (#427), with the page
};
std::string cloudPushJson(const CloudPush& push);

// A player's action from the Worker. `offline`: done while the app was away, so the Worker already
// showed it and rolled any dice (`rolled` is the result text).
struct CloudAction {
    long long seq = 0;
    std::string token, body, rolled;
    bool offline = false;
};
// The actions in a pull answer, nullopt if it isn't one.
std::optional<std::vector<CloudAction>> parseCloudPull(const std::string& body);

} // namespace dnd
