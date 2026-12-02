#pragma once

// A tiny read-only web server for sharing the Player View with phones and laptops on the same
// network. It serves one page, its state as JSON and the current handout image, all under a
// random access code: http://<ip>:<port>/<code>/

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace dnd {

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

// 8 random letters and digits (no look-alikes).
std::string randomAccessCode();
// The address other devices on the network reach this computer at ("" if unknown).
std::string localIpAddress();

class LanServer {
public:
    ~LanServer();
    // Listens on the first free port from `port` on; false with `error` on failure.
    bool start(int port, std::string& error);
    void stop();
    bool running() const { return running_; }
    int port() const { return port_; }
    const std::string& code() const { return code_; }
    std::string url() const; // http://192.168.1.20:8650/abcd1234/
    // The page's data (called by the app whenever the Player View changes).
    void setState(std::string json, std::string handoutPath);

private:
    void serve();

    std::thread thread_;
    std::atomic<bool> running_{false};
    long long socket_ = -1;
    int port_ = 0;
    std::string code_;
    std::mutex mutex_;
    std::string json_ = "{}", handout_;
};

} // namespace dnd
