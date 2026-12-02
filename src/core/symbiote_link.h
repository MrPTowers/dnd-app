#pragma once

// The connection to the DnD Toolbox Symbiote in TaleSpire. A server on 127.0.0.1 only (other
// devices can't reach it) answers under a pairing token the DM pastes into the Symbiote once:
//   GET  /symbiote/<token>/state   the app's state for the Symbiote (JSON)
//   POST /symbiote/<token>/event   one event from the Symbiote (JSON, sent as text/plain so the
//                                  browser doesn't need a preflight)
// Any other path or a wrong token is a 404.

#include "core/lan_server.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

constexpr int kSymbiotePort = 8670; // first port tried (the Symbiote scans 8670-8689)

struct SymbioteReply {
    HttpResponse response;
    std::optional<std::string> event; // the posted event's body
};
SymbioteReply handleSymbioteRequest(const std::string& request, const std::string& token, const std::string& stateJson);

// A new pairing token: 12 letters and digits.
std::string newSymbioteToken();

class SymbioteLink {
public:
    bool start(const std::string& token, std::string& error);
    void stop();
    bool running() const { return server_.running(); }
    int port() const { return server_.port(); }
    void setState(std::string json);
    // Events received since the last call, oldest first.
    std::vector<std::string> takeEvents();
    // Seconds since the Symbiote last reached the app (-1 = never since start).
    double secondsSinceContact() const;

private:
    std::string token_;
    std::mutex mutex_;
    std::string state_ = "{}";
    std::vector<std::string> events_;
    std::atomic<long long> lastContact_{0}; // steady_clock ticks, 0 = never
    HttpServer server_;                     // last: stopped before the state it reads goes away
};

} // namespace dnd
