#include "core/symbiote_link.h"

#include "core/log.h"

#include <random>
#include <sstream>

namespace dnd {

SymbioteReply handleSymbioteRequest(const std::string& request, const std::string& token, const std::string& stateJson,
                                    const std::string& mapPng) {
    SymbioteReply reply;
    HttpResponse& r = reply.response;
    r.body = "Not found";
    std::istringstream in(request);
    std::string method, target;
    in >> method >> target;
    target = target.substr(0, target.find('?'));
    const std::string prefix = "/symbiote/" + token + "/";
    if (token.empty() || target.rfind(prefix, 0) != 0) return reply;
    const std::string rest = target.substr(prefix.size());
    if (rest != "state" && rest != "event" && rest != "map") return reply;
    if (rest == "map" && mapPng.empty()) return reply;
    r.allowAnyOrigin = true; // the token in the path is the secret
    r.body.clear();
    if (method == "OPTIONS") {
        r.status = 204;
    } else if (method == "GET" && rest == "state") {
        r.status = 200;
        r.contentType = "application/json";
        r.body = stateJson;
    } else if (method == "GET" && rest == "map") {
        r.status = 200;
        r.contentType = "image/png";
        r.body = mapPng;
    } else if (method == "POST" && rest == "event") {
        r.status = 204;
        reply.event = httpRequestBody(request);
    } else {
        r.status = 405;
    }
    return reply;
}

std::string newSymbioteToken() {
    static const char* alphabet = "abcdefghjkmnpqrstuvwxyz23456789";
    std::random_device rd;
    std::uniform_int_distribution<int> pick(0, 30);
    std::string token;
    for (int i = 0; i < 12; ++i) token.push_back(alphabet[pick(rd)]);
    return token;
}

bool SymbioteLink::start(const std::string& token, std::string& error) {
    if (running()) return true;
    token_ = token;
    lastContact_ = 0;
    const bool ok = server_.start(
        kSymbiotePort, true,
        [this](const std::string& request) {
            std::string state, png;
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                state = state_;
                if (request.find("/map") != std::string::npos) png = mapPng_;
            }
            SymbioteReply reply = handleSymbioteRequest(request, token_, state, png);
            if (reply.response.allowAnyOrigin && reply.response.status < 300) {
                lastContact_ = std::chrono::steady_clock::now().time_since_epoch().count();
                if (reply.event) {
                    const std::lock_guard<std::mutex> lock(mutex_);
                    if (events_.size() < 1000) events_.push_back(std::move(*reply.event));
                }
            }
            return reply.response;
        },
        error);
    if (ok) log::info("TaleSpire Symbiote link on 127.0.0.1:" + std::to_string(port()));
    return ok;
}

void SymbioteLink::stop() {
    if (!running()) return;
    server_.stop();
    log::info("TaleSpire Symbiote link stopped");
}

void SymbioteLink::setMapPicture(std::string png) {
    const std::lock_guard<std::mutex> lock(mutex_);
    mapPng_ = std::move(png);
}

void SymbioteLink::setState(std::string json) {
    const std::lock_guard<std::mutex> lock(mutex_);
    state_ = std::move(json);
}

std::vector<std::string> SymbioteLink::takeEvents() {
    const std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    out.swap(events_);
    return out;
}

double SymbioteLink::secondsSinceContact() const {
    const long long last = lastContact_;
    if (last == 0) return -1;
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double>(now - std::chrono::steady_clock::duration(last)).count();
}

} // namespace dnd
