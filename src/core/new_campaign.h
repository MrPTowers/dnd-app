#pragma once

// A new campaign in the same world (#440): the usual folder layout, the app's Campaign.md, and optionally the current
// campaign's settings and some of its characters.

#include <string>
#include <vector>

namespace dnd {

// Where new campaigns of this campaign's world go: the "Campaigns" folder it sits in ("Sagar/Campaigns/X" ->
// "Sagar/Campaigns"), else the folder it sits in ("" = the vault's top).
std::string campaignsFolderOf(const std::string& campaignFolder);
// The world's name for that folder: "Sagar" for "Sagar/Campaigns" ("" when there is none).
std::string worldNameOf(const std::string& campaignsFolder);
// A name usable as a folder on Windows and Linux; `why` says what's wrong.
bool validCampaignName(const std::string& name, std::string* why = nullptr);

// The Campaign.md settings carried over (crit rule, downtime, encumbrance, leveling, weather), plus "folder-*" layout
// overrides with the old campaign's folder replaced by the new one.
extern const std::vector<std::string> kCarriedCampaignSettings;

struct NewCampaign {
    std::string parent;                  // vault-relative folder it goes in ("Sagar/Campaigns")
    std::string name;                    // its folder name
    std::string from;                    // the campaign to copy from (vault-relative folder; "" = none)
    bool copySettings = false;           // Campaign.md settings, dice macros, the player page's house rules
    std::vector<std::string> characters; // file names (without .json) in from's Characters folder
    std::string gameDate;                // "357-05-04 14:13" ("" = none)
};
// Makes it; returns the new campaign's folder (vault-relative), "" with `error` on failure. Never overwrites: an
// existing folder of that name is an error.
std::string createCampaign(const std::string& vaultRoot, const NewCampaign& spec, std::string* error = nullptr);

} // namespace dnd
