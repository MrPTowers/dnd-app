#include "test_framework.h"

#include "core/character.h"
#include "core/invite.h"
#include "core/player_sheet.h"

#include <nlohmann/json.hpp>

namespace {
std::vector<dnd::Character> party() {
    dnd::Character open, linked, building;
    open.name = "Icarus";
    open.classes = {{"Wizard", "", 3, 6, 0}};
    linked.name = "Vex";
    linked.playerToken = "tok1234567890abc";
    building.name = "New Character";
    building.buildState = "building";
    return {open, linked, building};
}

std::string joinBody(const std::string& id, const std::string& player, const std::string& character) {
    return nlohmann::json{{"op", "join"}, {"id", id}, {"player", player}, {"character", character}}.dump();
}
} // namespace

TEST(invite_code_and_file) {
    const std::string code = dnd::newInviteCode();
    CHECK(code.size() == 6 && dnd::normalizeInviteCode(code) == code);
    CHECK(dnd::normalizeInviteCode(" k7q-m2p ") == "K7QM2P");

    dnd::CampaignInvite invite;
    invite.enabled = true;
    invite.code = "K7QM2P";
    invite.expires = 2000;
    invite.requests.push_back({"r1", "Ana", "Icarus", "accepted", "tok", 100});
    const auto back = dnd::parseInvite(dnd::inviteJson(invite));
    CHECK(back.enabled && back.code == "K7QM2P" && back.expires == 2000 && back.requests.size() == 1);
    CHECK(back.requests[0].player == "Ana" && back.requests[0].status == "accepted" && back.requests[0].token == "tok");
    CHECK(!dnd::parseInvite("nope").enabled);

    CHECK(invite.open(1999) && !invite.open(2000));
    invite.expires = 0;
    CHECK(invite.open(1LL << 40));
    invite.enabled = false;
    CHECK(!invite.open(0));
    CHECK(dnd::inviteExpiryText(invite, 0) == "Never expires");
}

TEST(invite_requests) {
    const auto members = party();
    const auto claimable = dnd::claimableCharacters(members);
    CHECK(claimable.size() == 1 && claimable[0]->name == "Icarus"); // linked and builder slots aren't

    dnd::CampaignInvite invite;
    CHECK(dnd::invitePageJson(invite, members).empty());                               // off
    CHECK(!dnd::addJoinRequest(invite, joinBody("r1", "Ana", "Icarus"), members, 10)); // closed
    invite.enabled = true;
    invite.code = "ABC234";
    CHECK(dnd::addJoinRequest(invite, joinBody("r1", "Ana", "Icarus"), members, 10));
    CHECK(!dnd::addJoinRequest(invite, joinBody("r1", "Ana", "Icarus"), members, 10)); // same id
    CHECK(!dnd::addJoinRequest(invite, joinBody("r2", "Ben", "Vex"), members, 10));    // has a link
    CHECK(!dnd::addJoinRequest(invite, joinBody("r2", "  ", ""), members, 10));        // no name
    CHECK(dnd::addJoinRequest(invite, joinBody("r2", "Ben", "Icarus"), members, 11));
    CHECK(dnd::addJoinRequest(invite, joinBody("r3", "Cy", ""), members, 12)); // build a new one
    CHECK(invite.pending() == 3);

    // Accepting Ana's claim turns Ben's claim on the same character down; Cy's build waits.
    CHECK(dnd::acceptJoinRequest(invite, "r1", "newtoken"));
    CHECK(!dnd::acceptJoinRequest(invite, "r1", "again")); // already answered
    CHECK(invite.requests[1].status == "declined" && invite.requests[2].status == "pending");
    CHECK(dnd::declineJoinRequest(invite, "r3") && invite.pending() == 0);

    const auto page = nlohmann::json::parse(dnd::invitePageJson(invite, members));
    CHECK(page["code"] == "ABC234" && page["characters"].size() == 1);
    CHECK(page["requests"]["r1"]["link"] == "c/newtoken/" && page["requests"]["r3"]["status"] == "declined");

    dnd::pruneJoinRequests(invite, 12 + 31LL * 24 * 3600);
    CHECK(invite.requests.empty());
}

TEST(invite_join_page_requests) {
    auto members = party();
    dnd::CampaignInvite invite;
    invite.enabled = true;
    invite.code = "ABC234";
    invite.expires = 1000;
    invite.requests.push_back({"r9", "Dee", "", "accepted", "tok9", 1});
    const std::string json = dnd::invitePageJson(invite, members);
    std::vector<dnd::PlayerAction> actions;
    const auto get = [&](const std::string& target, long long now = 10) {
        return dnd::handleJoinRequest("GET " + target + " HTTP/1.1\r\n\r\n", json, now, actions);
    };
    CHECK(get("/j").status == 301);
    CHECK(get("/j/").status == 200 && get("/j/").body.find("Join") != std::string::npos);
    CHECK(get("/j/abc234").status == 301 && get("/j/abc234").body == "/j/abc234/");
    CHECK(get("/j/abc234/").status == 200);
    auto info = nlohmann::json::parse(get("/j/abc234/info.json").body);
    CHECK(info["open"] == true && info["characters"].size() == 1 && info["characters"][0]["name"] == "Icarus");
    info = nlohmann::json::parse(get("/j/ABC234/info.json?r=r9").body);
    CHECK(info["request"]["link"] == "c/tok9/");
    info = nlohmann::json::parse(get("/j/ABC234/info.json?r=unknown").body);
    CHECK(info["request"]["status"] == "pending"); // the app hasn't taken it in yet
    info = nlohmann::json::parse(get("/j/ABC234/info.json", 1000).body);
    CHECK(info["open"] == false && info["reason"] == "expired");
    info = nlohmann::json::parse(get("/j/WRONG1/info.json").body);
    CHECK(info["open"] == false && !info.contains("characters"));

    const auto post = [&](const std::string& body, long long now = 10) {
        return nlohmann::json::parse(dnd::handleJoinRequest("POST /j/ABC234/join HTTP/1.1\r\nContent-Length: " +
                                                                std::to_string(body.size()) + "\r\n\r\n" + body,
                                                            json, now, actions)
                                         .body);
    };
    CHECK(post(R"({"player":"Ana","character":"Icarus"})")["ok"] == true);
    CHECK(post(R"({"player":"Ben","character":"Vex"})")["ok"] == false); // not claimable
    CHECK(post(R"({"player":"","character":""})")["ok"] == false);
    CHECK(post(R"({"player":"Cy","character":""})", 1000)["ok"] == false); // expired
    CHECK(actions.size() == 1 && actions[0].token.empty());
    if (actions.size() == 1) {
        const auto queued = nlohmann::json::parse(actions[0].body);
        CHECK(queued["op"] == "join" && queued["player"] == "Ana" && queued["character"] == "Icarus");
        CHECK(dnd::addJoinRequest(invite, actions[0].body, members, 10));
    }
    // Through the sharing server.
    dnd::PlayerSheetSite site;
    site.inviteJson = json;
    std::vector<dnd::PlayerAction> more;
    CHECK(dnd::handlePlayerSiteRequest("GET /j/ABC234/ HTTP/1.1\r\n\r\n", "abcd2345", site, more).status == 200);
    site.inviteJson.clear(); // invites off: the page still loads, info.json says it's closed
    const auto off = dnd::handlePlayerSiteRequest("GET /j/ABC234/info.json HTTP/1.1\r\n\r\n", "abcd2345", site, more);
    CHECK(nlohmann::json::parse(off.body)["open"] == false);
}
