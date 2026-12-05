#include "core/invite.h"

#include "core/character.h"
#include "core/player_sheet.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <random>
#include <sstream>

namespace dnd {

extern const char* const kJoinPageChunks[]; // generated from assets/player_page/join.html

using json = nlohmann::json;

int CampaignInvite::pending() const {
    return static_cast<int>(
        std::count_if(requests.begin(), requests.end(), [](const JoinRequest& r) { return r.status == "pending"; }));
}

std::string newInviteCode() {
    static const char kChars[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
    std::random_device device;
    std::uniform_int_distribution<std::size_t> pick(0, sizeof(kChars) - 2);
    std::string code;
    for (int i = 0; i < 6; ++i) code += kChars[pick(device)];
    return code;
}

std::string normalizeInviteCode(const std::string& code) {
    std::string out;
    for (const unsigned char ch : code)
        if (std::isalnum(ch)) out += static_cast<char>(std::toupper(ch));
    return out;
}

std::string inviteJson(const CampaignInvite& invite) {
    json requests = json::array();
    for (const auto& r : invite.requests)
        requests.push_back({{"id", r.id},
                            {"player", r.player},
                            {"character", r.character},
                            {"status", r.status},
                            {"token", r.token},
                            {"time", r.time}});
    return json{{"enabled", invite.enabled}, {"code", invite.code}, {"expires", invite.expires}, {"requests", requests}}
        .dump(1);
}

CampaignInvite parseInvite(const std::string& text) {
    CampaignInvite invite;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return invite;
    try {
        invite.enabled = j.value("enabled", false);
        invite.code = normalizeInviteCode(j.value("code", std::string()));
        invite.expires = j.value("expires", 0LL);
        for (const auto& r : j.value("requests", json::array())) {
            if (!r.is_object()) continue;
            JoinRequest request;
            request.id = r.value("id", std::string());
            request.player = r.value("player", std::string());
            request.character = r.value("character", std::string());
            request.status = r.value("status", std::string("pending"));
            request.token = r.value("token", std::string());
            request.time = r.value("time", 0LL);
            if (!request.id.empty()) invite.requests.push_back(std::move(request));
        }
    } catch (const json::exception&) {
        return CampaignInvite{};
    }
    return invite;
}

std::vector<const Character*> claimableCharacters(const std::vector<Character>& party) {
    std::vector<const Character*> out;
    for (const auto& c : party)
        if (c.buildState.empty() && c.playerToken.empty()) out.push_back(&c);
    return out;
}

std::string invitePageJson(const CampaignInvite& invite, const std::vector<Character>& party) {
    if (!invite.enabled || invite.code.empty()) return "";
    json characters = json::array();
    for (const Character* c : claimableCharacters(party))
        characters.push_back({{"name", c->name}, {"line", c->classLine()}});
    json requests = json::object();
    for (const auto& r : invite.requests) {
        json entry{{"status", r.status}};
        if (r.status == "accepted" && !r.token.empty()) entry["link"] = "c/" + r.token + "/";
        requests[r.id] = entry;
    }
    return json{{"code", invite.code}, {"expires", invite.expires}, {"characters", characters}, {"requests", requests}}
        .dump();
}

const JoinRequest* addJoinRequest(CampaignInvite& invite, const std::string& body, const std::vector<Character>& party,
                                  long long now) {
    const json j = json::parse(body, nullptr, false);
    if (!j.is_object() || j.value("op", std::string()) != "join" || !invite.open(now)) return nullptr;
    JoinRequest r;
    try {
        r.id = j.value("id", std::string());
        r.player = trim(j.value("player", std::string())).substr(0, 40);
        r.character = j.value("character", std::string());
    } catch (const json::exception&) {
        return nullptr;
    }
    if (r.id.empty() || r.id.size() > 40 || r.player.empty()) return nullptr;
    if (std::any_of(invite.requests.begin(), invite.requests.end(),
                    [&r](const JoinRequest& o) { return o.id == r.id; }))
        return nullptr;
    if (!r.character.empty()) {
        const auto claimable = claimableCharacters(party);
        if (std::none_of(claimable.begin(), claimable.end(),
                         [&r](const Character* c) { return c->name == r.character; }))
            return nullptr;
    }
    r.time = now;
    invite.requests.push_back(std::move(r));
    return &invite.requests.back();
}

bool acceptJoinRequest(CampaignInvite& invite, const std::string& id, const std::string& token) {
    const auto it = std::find_if(invite.requests.begin(), invite.requests.end(),
                                 [&id](const JoinRequest& r) { return r.id == id && r.status == "pending"; });
    if (it == invite.requests.end() || token.empty()) return false;
    it->status = "accepted";
    it->token = token;
    if (!it->character.empty())
        for (auto& other : invite.requests)
            if (&other != &*it && other.status == "pending" && other.character == it->character)
                other.status = "declined";
    return true;
}

bool declineJoinRequest(CampaignInvite& invite, const std::string& id) {
    for (auto& r : invite.requests)
        if (r.id == id && r.status == "pending") {
            r.status = "declined";
            return true;
        }
    return false;
}

void pruneJoinRequests(CampaignInvite& invite, long long now) {
    auto& list = invite.requests;
    list.erase(std::remove_if(list.begin(), list.end(),
                              [now](const JoinRequest& r) {
                                  return r.status != "pending" && r.time > 0 && now - r.time > 30LL * 24 * 3600;
                              }),
               list.end());
    if (list.size() > 100) list.erase(list.begin(), list.end() - 100);
}

std::string inviteExpiryText(const CampaignInvite& invite, long long now) {
    if (invite.expires == 0) return "Never expires";
    const std::time_t t = static_cast<std::time_t>(invite.expires);
    char day[32] = {};
    std::strftime(day, sizeof(day), "%b %d, %H:%M", std::localtime(&t));
    return std::string(now < invite.expires ? "Works until " : "Expired on ") + day;
}

const char* joinPageHtml() {
    static const std::string page = [] {
        std::string out;
        for (const char* const* chunk = kJoinPageChunks; *chunk; ++chunk) out += *chunk;
        return out;
    }();
    return page.c_str();
}

namespace {
HttpResponse jsonReply(const json& body) {
    HttpResponse r;
    r.status = 200;
    r.contentType = "application/json";
    r.body = body.dump();
    return r;
}
} // namespace

HttpResponse handleJoinRequest(const std::string& request, const std::string& inviteJson, long long now,
                               std::vector<PlayerAction>& actions) {
    HttpResponse r;
    r.body = "Not found";
    std::istringstream in(request);
    std::string method, target, query;
    in >> method >> target;
    if (const auto q = target.find('?'); q != std::string::npos) {
        query = target.substr(q + 1);
        target.resize(q);
    }
    if (target == "/j") { // add the slash so relative URLs work
        r.status = 301;
        r.body = "/j/";
        return r;
    }
    if (target.rfind("/j/", 0) != 0) return r;
    const std::string rest = target.substr(3);
    const auto slash = rest.find('/');
    const std::string code = normalizeInviteCode(rest.substr(0, slash));
    const std::string file = slash == std::string::npos ? "" : rest.substr(slash + 1);
    const auto page = [&r] {
        r.status = 200;
        r.contentType = "text/html; charset=utf-8";
        r.body = joinPageHtml();
        return r;
    };
    if (code.empty()) return method == "GET" ? page() : r; // /j/: type the code
    if (slash == std::string::npos) {
        r.status = 301;
        r.body = "/j/" + rest + "/";
        return r;
    }
    const json invite = inviteJson.empty() ? json() : json::parse(inviteJson, nullptr, false);
    const bool known = invite.is_object() && invite.value("code", std::string()) == code;
    const long long expires = known ? invite.value("expires", 0LL) : 0;
    const bool open = known && (expires == 0 || now < expires);
    if (method == "GET" && (file.empty() || file == "index.html")) return page();
    if (method == "GET" && file == "info.json") {
        json reply{{"open", open}, {"appOnline", true}};
        if (known && !open) reply["reason"] = "expired";
        if (open) reply["characters"] = invite.value("characters", json::array());
        if (query.rfind("r=", 0) == 0 && known) {
            const std::string id =
                query.substr(2, query.find('&') == std::string::npos ? std::string::npos : query.find('&') - 2);
            const json requests = invite.value("requests", json::object());
            // Not answered and not in the list yet: the app hasn't taken it in yet.
            reply["request"] = requests.contains(id) ? requests[id] : json{{"status", "pending"}};
        }
        return jsonReply(reply);
    }
    if (method == "POST" && file == "join") {
        if (!open) return jsonReply({{"ok", false}, {"error", "This invite doesn't work any more. Ask your DM."}});
        const json j = json::parse(httpRequestBody(request), nullptr, false);
        if (!j.is_object()) return jsonReply({{"ok", false}, {"error", "That didn't work."}});
        const std::string player = trim(j.value("player", std::string()));
        const std::string character = j.value("character", std::string());
        if (player.empty()) return jsonReply({{"ok", false}, {"error", "Type your name first."}});
        if (!character.empty()) {
            bool claimable = false;
            for (const auto& c : invite.value("characters", json::array()))
                if (c.is_object() && c.value("name", std::string()) == character) claimable = true;
            if (!claimable) return jsonReply({{"ok", false}, {"error", "That character was taken. Pick another."}});
        }
        const std::string id = newPlayerToken();
        actions.push_back(
            {"", json{{"op", "join"}, {"id", id}, {"player", player.substr(0, 40)}, {"character", character}}.dump()});
        return jsonReply({{"ok", true}, {"id", id}});
    }
    if (method != "GET") r.status = 405;
    return r;
}

} // namespace dnd
