#pragma once

// Player pages in the cloud, on the app side: sets up the Cloudflare Worker on the DM's account
// (Settings), then keeps the open campaign's sheets, roll feed and Player View there and brings
// back what players did, also while the app was closed. See core/cloud_sync.h.

#include "core/cloud_sync.h"
#include "core/lan_server.h"

#include <memory>
#include <string>
#include <vector>

namespace MyApp {

void CloudSyncTick();             // once per frame: follows the open campaign, applies setup results
bool CloudSyncActive();           // set up, not paused, and a campaign is open
bool CloudSyncReachable();        // the last request to the Worker worked
std::string CloudPlayerBaseUrl(); // "https://dnd-toolbox.x.workers.dev/p/<campaign key>/" ("" when inactive)
std::string CloudSharedUrl();     // the read-only page for the whole party ("" when inactive)

// What the pages show (sent when it changed). Call CloudActionsApplied first: the cloud shows actions
// the sheets don't have yet on top of them.
void CloudPublishParty(const std::vector<dnd::PartySheet>& party, const std::string& feedJson);
void CloudPublishView(const std::string& viewJson);
void CloudPublishInvite(const std::string& inviteJson);              // core/invite.h invitePageJson() ("" = off)
void CloudPublishLevelUp(std::shared_ptr<const std::string> json);   // core/level_up.h, sent once per change
void CloudPublishPortraits(std::shared_ptr<const std::string> json); // dnd::portraitsJson(), sent once per change
// Players' actions that arrived, oldest first; CloudActionsApplied once they're in the sheets.
std::vector<dnd::CloudAction> TakeCloudActions();
void CloudActionsApplied(long long seq);

void DrawCloudSettings(); // the Settings card body

} // namespace MyApp
