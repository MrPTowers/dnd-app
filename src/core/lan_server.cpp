#include "core/lan_server.h"
#include "core/level_up.h"
#include "core/text.h"

#include "core/log.h"
#include "core/player_sheet.h"
#include "core/storage.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <optional>
#include <random>
#include <sstream>
#include <utility>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
#define DND_CLOSE_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
#define DND_CLOSE_SOCKET close
#endif

namespace dnd {

// The address other devices on the network reach this computer at ("" if unknown).
static std::string localIpAddress();

std::string imageContentType(const std::string& path) {
    std::string ext = path.substr(path.find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "gif") return "image/gif";
    if (ext == "bmp") return "image/bmp";
    if (ext == "webp") return "image/webp";
    return "application/octet-stream";
}

std::string httpResponseText(const HttpResponse& response) {
    const char* reason = response.status == 200   ? "OK"
                         : response.status == 204 ? "No Content"
                         : response.status == 301 ? "Moved Permanently"
                         : response.status == 400 ? "Bad Request"
                         : response.status == 405 ? "Method Not Allowed"
                                                  : "Not Found";
    std::string head = "HTTP/1.1 " + std::to_string(response.status) + " " + reason + "\r\n";
    head += "Content-Type: " + response.contentType + "\r\n";
    head += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
    if (response.status == 301) head += "Location: " + response.body + "\r\n";
    if (response.allowAnyOrigin)
        head += "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST\r\n"
                "Access-Control-Allow-Private-Network: true\r\n";
    // No Referer: a player's link (its secret token) never goes to another site (#462).
    head += "Cache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n"
            "Referrer-Policy: no-referrer\r\n\r\n";
    return head + response.body;
}

std::string randomAccessCode() {
    static const char* alphabet = "abcdefghjkmnpqrstuvwxyz23456789";
    std::random_device rd;
    std::uniform_int_distribution<int> pick(0, 30);
    std::string code;
    for (int i = 0; i < 8; ++i) code.push_back(alphabet[pick(rd)]);
    return code;
}

namespace {
bool socketsReady() {
#ifdef _WIN32
    static const bool ok = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return ok;
#else
    return true;
#endif
}
} // namespace

std::string localIpAddress() {
    if (!socketsReady()) return "";
    // Connecting a UDP socket sends nothing but picks the interface used for the LAN.
    const SocketHandle s = socket(AF_INET, SOCK_DGRAM, 0);
    std::string ip;
    sockaddr_in remote{};
    remote.sin_family = AF_INET;
    remote.sin_port = htons(80);
    inet_pton(AF_INET, "192.168.0.1", &remote.sin_addr);
    if (connect(s, reinterpret_cast<sockaddr*>(&remote), sizeof(remote)) == 0) {
        sockaddr_in local{};
        socklen_t len = sizeof(local);
        if (getsockname(s, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
            char buffer[INET_ADDRSTRLEN] = {};
            if (inet_ntop(AF_INET, &local.sin_addr, buffer, sizeof(buffer))) ip = buffer;
        }
    }
    DND_CLOSE_SOCKET(s);
    return ip == "0.0.0.0" ? "" : ip;
}

namespace {
bool isChunked(const std::string& head) {
    return toLower(head).find("\r\ntransfer-encoding: chunked") != std::string::npos;
}

// Decodes a chunked body; nullopt while it's incomplete.
std::optional<std::string> dechunk(const std::string& body) {
    std::string out;
    std::size_t at = 0;
    while (true) {
        const auto line = body.find("\r\n", at);
        if (line == std::string::npos) return std::nullopt;
        const auto size = static_cast<std::size_t>(std::strtoul(body.c_str() + at, nullptr, 16));
        at = line + 2;
        if (size == 0) return out;
        // A size past the end (incomplete, or a bogus huge one) waits: never appended beyond the body (#462).
        if (size > body.size() || body.size() - at < size + 2) return std::nullopt;
        out.append(body, at, size);
        at += size + 2;
    }
}
} // namespace

std::string httpRequestBody(const std::string& request) {
    const auto end = request.find("\r\n\r\n");
    if (end == std::string::npos) return "";
    std::string body = request.substr(end + 4);
    if (isChunked(request.substr(0, end + 2))) return dechunk(body).value_or("");
    return body;
}

namespace {
// Content-Length from a request head (0 if missing).
std::size_t contentLength(const std::string& head) {
    const std::string lower = toLower(head);
    const auto at = lower.find("\r\ncontent-length:");
    if (at == std::string::npos) return 0;
    return static_cast<std::size_t>(std::strtoul(lower.c_str() + at + 17, nullptr, 10));
}
} // namespace

HttpServer::~HttpServer() { stop(); }

bool HttpServer::start(int port, bool loopbackOnly, Handler handler, std::string& error) {
    if (running_) return true;
    if (!socketsReady()) {
        error = "networking isn't available";
        return false;
    }
    const SocketHandle s = socket(AF_INET, SOCK_STREAM, 0);
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
    bool bound = false;
    for (int p = port; p < port + 20 && !bound; ++p) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(loopbackOnly ? INADDR_LOOPBACK : INADDR_ANY);
        addr.sin_port = htons(static_cast<unsigned short>(p));
        if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            bound = true;
            port_ = p;
        }
    }
    if (!bound || listen(s, 16) != 0) {
        DND_CLOSE_SOCKET(s);
        error = "no free port between " + std::to_string(port) + " and " + std::to_string(port + 19);
        return false;
    }
    handler_ = std::move(handler);
    socket_ = static_cast<long long>(s);
    running_ = true;
    thread_ = std::thread(&HttpServer::serve, this);
    return true;
}

void HttpServer::stop() {
    if (!running_) return;
    running_ = false;
    if (thread_.joinable()) thread_.join();
    // Let the connections being answered finish (they time out within a few seconds).
    for (int i = 0; i < 100 && active_ > 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    DND_CLOSE_SOCKET(static_cast<SocketHandle>(socket_));
    socket_ = -1;
}

void HttpServer::serve() {
    const auto listener = static_cast<SocketHandle>(socket_);
    constexpr int kMaxConnections = 32;
    while (running_) {
        // Wake up regularly so stop() doesn't wait on accept().
        fd_set set;
        FD_ZERO(&set);
        FD_SET(listener, &set);
        timeval timeout{0, 200000};
        if (select(static_cast<int>(listener) + 1, &set, nullptr, nullptr, &timeout) <= 0) continue;
        const SocketHandle client = accept(listener, nullptr, nullptr);
#ifdef _WIN32
        if (client == INVALID_SOCKET) continue;
        DWORD wait = 2000;
#else
        if (client < 0) continue;
        timeval wait{2, 0};
#endif
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait), sizeof(wait));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&wait), sizeof(wait));
        // Each connection on its own thread: a browser's idle spare connection (sent nothing yet)
        // would otherwise hold up every other request until it times out.
        if (active_ >= kMaxConnections) {
            DND_CLOSE_SOCKET(client);
            continue;
        }
        ++active_;
        std::thread([this, client] {
            answer(static_cast<long long>(client));
            --active_;
        }).detach();
    }
}

void HttpServer::answer(long long handle) {
    const auto client = static_cast<SocketHandle>(handle);
    constexpr std::size_t kMaxRequest = 4 * 1024 * 1024; // a background picture upload (#428): up to 2 MB, base64
    std::string request;
    char buffer[4096];
    auto complete = [&request] {
        const auto end = request.find("\r\n\r\n");
        if (end == std::string::npos) return false;
        if (isChunked(request.substr(0, end + 2))) return dechunk(request.substr(end + 4)).has_value();
        return request.size() >= end + 4 + contentLength(request.substr(0, end + 2));
    };
    // A whole request within 15 s: a client sending a byte now and then can't hold a connection (#462).
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!complete() && request.size() < kMaxRequest && std::chrono::steady_clock::now() < deadline) {
        const auto n = recv(client, buffer, sizeof(buffer), 0);
        if (n <= 0) break;
        request.append(buffer, static_cast<std::size_t>(n));
    }
    if (!request.empty()) {
        const std::string reply = httpResponseText(handler_(request));
        std::size_t sent = 0;
        while (sent < reply.size()) {
            const auto n = send(client, reply.data() + sent, static_cast<int>(reply.size() - sent), 0);
            if (n <= 0) break;
            sent += static_cast<std::size_t>(n);
        }
    }
    DND_CLOSE_SOCKET(client);
}

bool LanServer::start(int port, std::string& error) {
    if (running()) return true;
    code_ = randomAccessCode();
    const bool ok = server_.start(
        port, false,
        [this](const std::string& request) {
            PlayerSheetSite site;
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                site.viewJson = json_;
                site.handoutPath = handout_;
                site.party = party_;
                site.feedJson = feed_;
                site.groupFeeds = groupFeeds_;
                site.levelUpJson = levelUp_;
                site.builderJson = builder_;
                site.spellsJson = spells_;
                site.portraitsJson = portraits_;
                site.handoutImages = handoutImages_;
                site.inviteJson = invite_;
            }
            std::vector<PlayerAction> actions;
            HttpResponse response = handlePlayerSiteRequest(request, code_, site, actions);
            if (!actions.empty()) {
                const std::lock_guard<std::mutex> lock(mutex_);
                for (auto& a : actions)
                    if (actions_.size() < 500) actions_.push_back(std::move(a));
            }
            return response;
        },
        error);
    if (ok) log::info("Player View shared on port " + std::to_string(this->port()));
    return ok;
}

void LanServer::stop() {
    if (!running()) return;
    server_.stop();
    log::info("Player View sharing stopped");
}

std::string LanServer::baseUrl() const {
    const std::string ip = localIpAddress();
    return "http://" + (ip.empty() ? std::string("localhost") : ip) + ":" + std::to_string(port()) + "/";
}

std::string LanServer::url() const { return baseUrl() + code_ + "/"; }

void LanServer::setParty(std::vector<PartySheet> party) {
    const std::lock_guard<std::mutex> lock(mutex_);
    party_ = std::move(party);
}

void LanServer::setPortraits(std::shared_ptr<const std::string> json) {
    const std::lock_guard<std::mutex> lock(mutex_);
    portraits_ = std::move(json);
}

void LanServer::setHandoutImages(std::map<std::string, std::string> images) {
    const std::lock_guard<std::mutex> lock(mutex_);
    handoutImages_ = std::move(images);
}

void LanServer::setLevelUpData(std::shared_ptr<const std::string> json) {
    auto [withSpells, builder] = splitBuilderData(std::move(json));
    auto [levelUp, spells] = splitSpellInfo(std::move(withSpells));
    const std::lock_guard<std::mutex> lock(mutex_);
    levelUp_ = std::move(levelUp);
    builder_ = std::move(builder);
    spells_ = std::move(spells);
}

void LanServer::setRollFeed(std::string json) {
    const std::lock_guard<std::mutex> lock(mutex_);
    feed_ = std::move(json);
}

void LanServer::setGroupFeeds(std::map<std::string, std::string> feeds) {
    const std::lock_guard<std::mutex> lock(mutex_);
    groupFeeds_ = std::move(feeds);
}

void LanServer::setInvite(std::string json) {
    const std::lock_guard<std::mutex> lock(mutex_);
    invite_ = std::move(json);
}

std::vector<PlayerAction> LanServer::takePlayerActions() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(actions_, {});
}

void LanServer::setState(std::string json, std::string handoutPath) {
    const std::lock_guard<std::mutex> lock(mutex_);
    json_ = std::move(json);
    handout_ = std::move(handoutPath);
}

} // namespace dnd
