#pragma once

// Joining a campaign by invite: one code or link for the whole campaign. A player opens the join page
// (/j/<code>/ on the network sharing server, https://<worker>/j/<code> in the cloud), types their name
// and either claims a party character that has no player link yet or asks to build a new one. The
// request waits for the DM, who accepts or declines it in the app; once accepted, the join page sends
// the player on to their own page (/c/<token>/). The invite is off until the DM turns it on, can be
// reset (a new code) and can expire. Kept per campaign in <campaign>/DnD Toolbox/Invite.json.

#include "core/lan_server.h"

#include <string>
#include <vector>

namespace dnd {

struct Character;

struct JoinRequest {
    std::string id;                 // the secret the join page keeps to ask how it went
    std::string player;             // the name they typed
    std::string character;          // the character they claim ("" = build a new one)
    std::string status = "pending"; // pending | accepted | declined
    std::string token;              // accepted: their character's player link
    long long time = 0;             // when it came in (Unix seconds)
};

struct CampaignInvite {
    bool enabled = false;
    std::string code;      // "K7QM2P"
    long long expires = 0; // Unix seconds, 0 = never
    std::vector<JoinRequest> requests;

    bool open(long long now) const { return enabled && !code.empty() && (expires == 0 || now < expires); }
    int pending() const;
};

// Six capital letters and digits without look-alikes.
std::string newInviteCode();
// Uppercase, spaces and dashes dropped: "k7q-m2p" -> "K7QM2P".
std::string normalizeInviteCode(const std::string& code);

std::string inviteJson(const CampaignInvite& invite); // the Invite.json file
CampaignInvite parseInvite(const std::string& json);  // a fresh, closed invite if it isn't one

// The characters a player may claim: finished sheets without a player link.
std::vector<const Character*> claimableCharacters(const std::vector<Character>& party);

// What the join pages need (the servers get it each time the party changes): "" while the invite is
// off, else {"code","expires","characters":[{"name","line"}],"requests":{"<id>":{"status","link"}}}.
std::string invitePageJson(const CampaignInvite& invite, const std::vector<Character>& party);

// A join request from a page ({"op":"join","id","player","character"}): added as pending, or nullptr
// when it isn't one, the invite is closed, the id is already known, or the character can't be claimed.
const JoinRequest* addJoinRequest(CampaignInvite& invite, const std::string& body, const std::vector<Character>& party,
                                  long long now);
// The DM's answer. Accepting a claim declines the other requests for the same character.
bool acceptJoinRequest(CampaignInvite& invite, const std::string& id, const std::string& token);
bool declineJoinRequest(CampaignInvite& invite, const std::string& id);
// Drops answered requests older than 30 days, and the oldest past 100.
void pruneJoinRequests(CampaignInvite& invite, long long now);

// "Works until Dec 12" / "Expired on Dec 12" / "Never expires".
std::string inviteExpiryText(const CampaignInvite& invite, long long now);

// The join page (HTML), for serving it elsewhere (the cloud pages).
const char* joinPageHtml();

// Answers a request under /j (the join page): /j/ asks for the code, /j/<code>/ is the page,
// /j/<code>/info.json says whether the invite works, who can be claimed and (with ?r=<id>) how a
// request went, and POST /j/<code>/join queues a join request in `actions` (token "") and answers
// with its id. `inviteJson` is invitePageJson() ("" = invites off); `now` in Unix seconds.
HttpResponse handleJoinRequest(const std::string& request, const std::string& inviteJson, long long now,
                               std::vector<PlayerAction>& actions);

} // namespace dnd
