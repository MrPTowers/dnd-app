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

// The campaigns that aren't open keep their player links live too (#469): one sync each, with their own party and
// roll feed (no Player View or invite; the level-up data and portraits are the open campaign's, which hold every
// campaign's characters). CloudSyncCampaigns starts and stops them; CloudShutCampaign empties a campaign's cloud
// copy, so its links stop working (Player links off).
void CloudSyncCampaigns(const std::vector<std::string>& folders);
void CloudPublishCampaign(const std::string& folder, const std::vector<dnd::PartySheet>& party,
                          const std::string& feedJson);
std::vector<dnd::CloudAction> TakeCloudCampaignActions(const std::string& folder);
void CloudCampaignActionsApplied(const std::string& folder, long long seq);
void CloudShutCampaign(const std::string& folder);

void DrawCloudSettings();   // the Settings card body
void DrawCloudTokenField(); // where the token goes, and Set up
void DrawCloudProgress();   // what the set-up is doing, or what went wrong
// One campaign's pause (#405): its pages stay up for another computer, which keeps them in step from now on.
bool CloudCampaignPaused(const std::string& folder);
void SetCloudCampaignPaused(const std::string& folder, bool paused);
// The campaigns' keys for an export, made for one that never synced.
std::string CloudKeysOf(const std::vector<std::string>& folders);

} // namespace MyApp
