#pragma once

// A tiny web server for sharing the Player View with phones and laptops on the same network:
// the player page (see player_sheet.h), read-only under a random access code at
// http://<ip>:<port>/<code>/, with a player's own sheet editable at /c/<token>/, and the invite's join
// page at /j/<code>/.

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dnd {

// Something a player did on their sheet page (see player_sheet.h), as sent: {"op":"damage","amount":5}.
struct PlayerAction {
    std::string token;
    std::string body; // JSON
};

struct HttpResponse {
    int status = 404;
    std::string contentType = "text/plain; charset=utf-8";
    std::string body;
    bool allowAnyOrigin = false; // CORS: other pages (a TaleSpire Symbiote) may read it
};

// One party member's sheet for the player pages (see player_sheet.h).
struct PartySheet {
    std::string token;      // their player link ("" = none)
    std::string ownerJson;  // the whole sheet, for their own link
    std::string publicJson; // what the rest of the party sees
    std::string group = ""; // the campaign it's from: "" = the open one (#469); others see only their own campaign
};

std::string httpResponseText(const HttpResponse& response); // status line, headers and body

// "image/png" etc. from the file extension.
std::string imageContentType(const std::string& path);

// 8 random letters and digits (no look-alikes).
std::string randomAccessCode();

// The body of an HTTP request (after the blank line), "" if none.
std::string httpRequestBody(const std::string& request);

// A small HTTP/1.1 server on a background thread, one request per connection. `handler` gets the
// whole request (head and body) on the server thread.
class HttpServer {
public:
    using Handler = std::function<HttpResponse(const std::string& request)>;
    ~HttpServer();
    // Listens on the first free port from `port` on: on every network interface, or with
    // `loopbackOnly` only on 127.0.0.1 (unreachable from other devices). False with `error` on failure.
    bool start(int port, bool loopbackOnly, Handler handler, std::string& error);
    void stop();
    bool running() const { return running_; }
    int port() const { return port_; }

private:
    void serve();
    void answer(long long client); // reads one request and replies (on its own thread)

    Handler handler_;
    std::atomic<int> active_{0}; // connections being answered
    std::thread thread_;
    std::atomic<bool> running_{false};
    long long socket_ = -1;
    int port_ = 0;
};

class LanServer {
public:
    // Listens on the first free port from `port` on; false with `error` on failure.
    bool start(int port, std::string& error);
    void stop();
    bool running() const { return server_.running(); }
    int port() const { return server_.port(); }
    const std::string& code() const { return code_; }
    std::string url() const;     // http://192.168.1.20:8650/abcd1234/
    std::string baseUrl() const; // http://192.168.1.20:8650/
    // The page's data (called by the app whenever the Player View changes).
    void setState(std::string json, std::string handoutPath);
    // The party's sheets for the player pages, and what players did on their own sheets since
    // the last call.
    void setParty(std::vector<PartySheet> party);
    void setRollFeed(std::string json); // the party's roll feed (JSON array) for every sheet page
    void setGroupFeeds(std::map<std::string, std::string> feeds); // other campaigns' feeds (#469), by group
    void setLevelUpData(std::shared_ptr<const std::string> json); // core/level_up.h, for Level up
    void setPortraits(std::shared_ptr<const std::string> json);   // portraitsJson()
    // Revealed image handouts by id (served at handout-<id>).
    void setHandoutImages(std::map<std::string, std::string> images);
    void setInvite(std::string json); // core/invite.h invitePageJson() ("" = invites off)
    std::vector<PlayerAction> takePlayerActions();

private:
    std::string code_;
    std::mutex mutex_;
    std::string json_ = "{}", handout_;
    std::vector<PartySheet> party_;
    std::string feed_ = "[]";
    std::map<std::string, std::string> groupFeeds_;
    std::shared_ptr<const std::string> levelUp_;
    std::shared_ptr<const std::string> spells_;  // the level-up data's "spellInfo" part (spells.json)
    std::shared_ptr<const std::string> builder_; // the level-up data's "builder" part, served apart
    std::shared_ptr<const std::string> portraits_;
    std::map<std::string, std::string> handoutImages_;
    std::string invite_;
    std::vector<PlayerAction> actions_;
    HttpServer server_; // last: stopped before the state it reads goes away
};

} // namespace dnd
