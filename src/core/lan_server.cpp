#include "core/lan_server.h"

#include "core/log.h"
#include "core/storage.h"

#include <algorithm>
#include <cctype>
#include <random>
#include <sstream>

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

namespace {

const char* kPage = R"page(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Player View</title>
<style>
:root { --bg:#16120f; --surface:#221c17; --text:#efe6d4; --muted:#9c8f7c; --accent:#d4a548;
        --ok:#6cbf6a; --warn:#e0a03c; --bad:#d9534f; --info:#6fa8dc; }
* { box-sizing:border-box; }
body { margin:0; background:var(--bg); color:var(--text); font:18px/1.4 system-ui, sans-serif; padding:16px; }
h1 { font-family:Georgia, serif; color:var(--accent); text-align:center; margin:.2em 0; font-size:2em; }
.muted { color:var(--muted); }
.center { text-align:center; }
.row { display:flex; flex-wrap:wrap; align-items:center; gap:.4em .8em; padding:.6em .8em; border-radius:10px;
       margin:.35em 0; background:var(--surface); }
.row.current { outline:3px solid var(--accent); }
.row.down { opacity:.55; }
.name { font-family:Georgia, serif; font-size:1.25em; flex:1 1 10em; }
.chip { border:1px solid var(--warn); color:var(--warn); border-radius:999px; padding:0 .6em; font-size:.85em; }
.l0 { color:var(--ok); } .l1 { color:#a6b053; } .l2 { color:var(--warn); } .l3 { color:var(--bad); } .l4 { color:var(--muted); }
img { max-width:100%; max-height:80vh; display:block; margin:0 auto; border-radius:8px; }
#idle { margin-top:30vh; }
.jmap { position:relative; width:fit-content; margin:0 auto; }
.jmap img { margin:0; }
.text { white-space:pre-wrap; max-width:46em; margin:0 auto; font-size:1.15em; line-height:1.5; }
.jmap svg { position:absolute; inset:0; width:100%; height:100%; }
.party { position:absolute; width:20px; height:20px; margin:-10px 0 0 -10px; border-radius:50%;
         background:var(--ok); border:3px solid #000; }
</style></head>
<body><div id="app"><p class="center muted">Connecting...</p></div>
<script>
const esc = s => String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let last = '';
async function tick() {
  try {
    const r = await fetch('state.json', {cache:'no-store'});
    if (!r.ok) throw new Error();
    const text = await r.text();
    if (text !== last) { last = text; render(JSON.parse(text)); }
  } catch (e) {
    document.getElementById('app').innerHTML = '<p class="center muted">The DM stopped sharing (or the connection dropped). Retrying...</p>';
    last = '';
  }
  setTimeout(tick, 1000);
}
function render(s) {
  let h = '';
  if (s.journey) {
    const j = s.journey;
    const pts = j.path.map(p => p[0] + ',' + p[1]).join(' ');
    h = '<div class="jmap"><img src="' + esc(j.url) + '" alt=""><svg viewBox="0 0 1 1" preserveAspectRatio="none">' +
        '<polyline points="' + pts + '" fill="none" stroke="#000" stroke-width="7" vector-effect="non-scaling-stroke"/>' +
        '<polyline points="' + pts + '" fill="none" stroke="#6cbf6a" stroke-width="4" vector-effect="non-scaling-stroke"/>' +
        '</svg><div class="party" style="left:' + (j.party[0] * 100) + '%;top:' + (j.party[1] * 100) + '%"></div></div>' +
        '<h1>' + esc(j.title) + '</h1>';
  } else if (s.handout && s.handout.text) {
    h = '<h1>' + esc(s.handout.title) + '</h1><div class="text">' + esc(s.handout.text) + '</div>';
  } else if (s.handout) {
    h = '<img src="' + esc(s.handout.url) + '" alt=""><h1>' + esc(s.handout.title) + '</h1>';
  } else if (s.combat) {
    h = '<div class="muted">Round ' + s.round + '</div><h1>' + esc(s.current) + '\'s turn</h1>';
    if (s.upNext) h += '<p class="center muted">Up next: ' + esc(s.upNext) + '</p>';
    for (const e of s.entries) {
      h += '<div class="row' + (e.current ? ' current' : '') + (e.down ? ' down' : '') + '"><span class="name">' +
           esc(e.name) + '</span>';
      if (e.health) h += '<span class="l' + e.level + '">&#9829; ' + esc(e.health) + '</span>';
      for (const c of e.conditions) h += '<span class="chip">' + esc(c) + '</span>';
      h += '</div>';
    }
  } else {
    h = '<div id="idle" class="center"><h1>Waiting for the DM...</h1><p class="muted">This page updates by itself.</p></div>';
  }
  document.getElementById('app').innerHTML = h;
}
tick();
</script></body></html>
)page";

std::string contentTypeFor(const std::string& path) {
    std::string ext = path.substr(path.find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "gif") return "image/gif";
    if (ext == "bmp") return "image/bmp";
    if (ext == "webp") return "image/webp";
    return "application/octet-stream";
}

} // namespace

HttpResponse handleLanRequest(const std::string& request, const std::string& code, const std::string& stateJson,
                              const std::string& handoutPath) {
    HttpResponse r;
    r.body = "Not found";
    std::istringstream in(request);
    std::string method, target;
    in >> method >> target;
    if (method == "OPTIONS" && !code.empty() && target.substr(0, target.find('?')) == "/" + code + "/state.json") {
        r.status = 204;
        r.body.clear();
        r.allowAnyOrigin = true;
        return r;
    }
    if (method != "GET" || code.empty()) {
        r.status = method == "GET" ? 404 : 405;
        return r;
    }
    target = target.substr(0, target.find('?'));
    const std::string prefix = "/" + code;
    if (target == prefix) { // add the slash so relative URLs work
        r.status = 301;
        r.body = prefix + "/";
        return r;
    }
    if (target.rfind(prefix + "/", 0) != 0) return r;
    const std::string rest = target.substr(prefix.size() + 1);
    if (rest.empty() || rest == "index.html") {
        r.status = 200;
        r.contentType = "text/html; charset=utf-8";
        r.body = kPage;
    } else if (rest == "state.json") {
        r.status = 200;
        r.contentType = "application/json";
        r.body = stateJson;
        r.allowAnyOrigin = true;
    } else if (rest == "handout" && !handoutPath.empty()) {
        if (auto data = readFile(handoutPath)) {
            r.status = 200;
            r.contentType = contentTypeFor(handoutPath);
            r.body = std::move(*data);
        }
    }
    return r;
}

std::string httpResponseText(const HttpResponse& response) {
    const char* reason = response.status == 200   ? "OK"
                         : response.status == 204 ? "No Content"
                         : response.status == 301 ? "Moved Permanently"
                         : response.status == 405 ? "Method Not Allowed"
                                                  : "Not Found";
    std::string head = "HTTP/1.1 " + std::to_string(response.status) + " " + reason + "\r\n";
    head += "Content-Type: " + response.contentType + "\r\n";
    head += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
    if (response.status == 301) head += "Location: " + response.body + "\r\n";
    if (response.allowAnyOrigin)
        head += "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET\r\n"
                "Access-Control-Allow-Private-Network: true\r\n";
    head += "Cache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n";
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

LanServer::~LanServer() { stop(); }

bool LanServer::start(int port, std::string& error) {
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
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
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
    socket_ = static_cast<long long>(s);
    code_ = randomAccessCode();
    running_ = true;
    thread_ = std::thread(&LanServer::serve, this);
    log::info("Player View shared on port " + std::to_string(port_));
    return true;
}

void LanServer::stop() {
    if (!running_) return;
    running_ = false;
    if (thread_.joinable()) thread_.join();
    DND_CLOSE_SOCKET(static_cast<SocketHandle>(socket_));
    socket_ = -1;
    log::info("Player View sharing stopped");
}

std::string LanServer::url() const {
    const std::string ip = localIpAddress();
    return "http://" + (ip.empty() ? std::string("localhost") : ip) + ":" + std::to_string(port_) + "/" + code_ + "/";
}

void LanServer::setState(std::string json, std::string handoutPath) {
    const std::lock_guard<std::mutex> lock(mutex_);
    json_ = std::move(json);
    handout_ = std::move(handoutPath);
}

void LanServer::serve() {
    const auto listener = static_cast<SocketHandle>(socket_);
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
        std::string request;
        char buffer[2048];
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 8192) {
            const auto n = recv(client, buffer, sizeof(buffer), 0);
            if (n <= 0) break;
            request.append(buffer, static_cast<std::size_t>(n));
        }
        if (!request.empty()) {
            std::string json, handout;
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                json = json_;
                handout = handout_;
            }
            const std::string reply = httpResponseText(handleLanRequest(request, code_, json, handout));
            std::size_t sent = 0;
            while (sent < reply.size()) {
                const auto n = send(client, reply.data() + sent, static_cast<int>(reply.size() - sent), 0);
                if (n <= 0) break;
                sent += static_cast<std::size_t>(n);
            }
        }
        DND_CLOSE_SOCKET(client);
    }
}

} // namespace dnd
