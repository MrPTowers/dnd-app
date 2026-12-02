#pragma once

// A tiny read-only web server for sharing the Player View with phones and laptops on the same
// network. It serves one page, its state as JSON and the current handout image, all under a
// random access code: http://<ip>:<port>/<code>/

#include <atomic>
#include <functional>
#include <map>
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

// Answers one request ("GET /code/state.json HTTP/1.1 ..."). `handoutPath` is the image file
// served at /code/handout ("" for none). state.json may be read cross-origin (its URL holds
// the access code); an OPTIONS preflight for it is answered with 204.
HttpResponse handleLanRequest(const std::string& request, const std::string& code, const std::string& stateJson,
                              const std::string& handoutPath);
std::string httpResponseText(const HttpResponse& response); // status line, headers and body

// "image/png" etc. from the file extension.
std::string imageContentType(const std::string& path);

// 8 random letters and digits (no look-alikes).
std::string randomAccessCode();
// The address other devices on the network reach this computer at ("" if unknown).
std::string localIpAddress();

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

    Handler handler_;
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
    // The players' sheet pages (/c/<token>/): sheet JSON by token, and what players did since the
    // last call.
    void setPlayerSheets(std::map<std::string, std::string> sheets);
    void setRollFeed(std::string json); // the party's roll feed (JSON array) for every sheet page
    std::vector<PlayerAction> takePlayerActions();

private:
    std::string code_;
    std::mutex mutex_;
    std::string json_ = "{}", handout_;
    std::map<std::string, std::string> sheets_;
    std::string feed_ = "[]";
    std::vector<PlayerAction> actions_;
    HttpServer server_; // last: stopped before the state it reads goes away
};

} // namespace dnd
