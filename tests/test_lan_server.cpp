#include "test_framework.h"

#include "core/lan_server.h"
#include "core/player_sheet.h"

#include <cstdio>
#include <filesystem>

namespace {

dnd::HttpResponse handle(const std::string& request, const std::string& code, const std::string& state,
                         const std::string& handout) {
    dnd::PlayerSheetSite site;
    site.viewJson = state;
    site.handoutPath = handout;
    std::vector<dnd::PlayerAction> actions;
    return dnd::handlePlayerSiteRequest(request, code, site, actions);
}

} // namespace

TEST(lan_server_routes) {
    const std::string code = "abcd2345";
    auto r = handle("GET /abcd2345/ HTTP/1.1\r\nHost: x\r\n\r\n", code, "{\"round\":1}", "");
    CHECK(r.status == 200 && r.contentType.find("text/html") == 0 && r.body.find("live.json") != std::string::npos);
    r = handle("GET /abcd2345/state.json?t=1 HTTP/1.1\r\n\r\n", code, "{\"round\":1}", "");
    CHECK(r.status == 200 && r.body == "{\"round\":1}" && r.contentType == "application/json");
    r = handle("GET /abcd2345 HTTP/1.1\r\n\r\n", code, "{}", "");
    CHECK(r.status == 301 && dnd::httpResponseText(r).find("Location: /abcd2345/") != std::string::npos);
    CHECK(handle("GET /wrongcode/state.json HTTP/1.1\r\n\r\n", code, "{}", "").status == 404);
    CHECK(handle("GET /abcd2345/handout HTTP/1.1\r\n\r\n", code, "{}", "").status == 404);
    CHECK(handle("POST /abcd2345/ HTTP/1.1\r\n\r\n", code, "{}", "").status == 405);
    CHECK(handle("GET /abcd2345/../etc/passwd HTTP/1.1\r\n\r\n", code, "{}", "").status == 404);
    const std::string text = dnd::httpResponseText({200, "application/json", "{}"});
    CHECK(text.rfind("HTTP/1.1 200 OK\r\n", 0) == 0 && text.find("Content-Length: 2\r\n") != std::string::npos);
    const std::string a = dnd::randomAccessCode();
    CHECK(a.size() == 8 && a != dnd::randomAccessCode());
}

TEST(lan_server_cors) {
    const std::string code = "abcd2345";
    // state.json may be read by other pages (a TaleSpire Symbiote); the page itself may not.
    auto r = handle("GET /abcd2345/state.json HTTP/1.1\r\n\r\n", code, "{}", "");
    CHECK(dnd::httpResponseText(r).find("Access-Control-Allow-Origin: *\r\n") != std::string::npos);
    r = handle("GET /abcd2345/ HTTP/1.1\r\n\r\n", code, "{}", "");
    CHECK(dnd::httpResponseText(r).find("Access-Control") == std::string::npos);
    r = handle("OPTIONS /abcd2345/state.json HTTP/1.1\r\n\r\n", code, "{}", "");
    CHECK(r.status == 204 && r.body.empty());
    CHECK(dnd::httpResponseText(r).rfind("HTTP/1.1 204 No Content\r\n", 0) == 0);
    CHECK(handle("OPTIONS /wrongcode/state.json HTTP/1.1\r\n\r\n", code, "{}", "").status == 404);
}

TEST(lan_server_handout_images) {
    const std::string path = (std::filesystem::temp_directory_path() / "dnd_handout_test.png").string();
    {
        std::FILE* f = std::fopen(path.c_str(), "wb");
        std::fputs("PNGDATA", f);
        std::fclose(f);
    }
    dnd::PlayerSheetSite site;
    site.handoutImages["k2m3n4p5q6"] = path;
    std::vector<dnd::PlayerAction> actions;
    auto r =
        dnd::handlePlayerSiteRequest("GET /abcd2345/handout-k2m3n4p5q6 HTTP/1.1\r\n\r\n", "abcd2345", site, actions);
    CHECK(r.status == 200 && r.body == "PNGDATA" && r.contentType == "image/png");
    r = dnd::handlePlayerSiteRequest("GET /abcd2345/handout-nope HTTP/1.1\r\n\r\n", "abcd2345", site, actions);
    CHECK(r.status == 404);
    std::remove(path.c_str());
}

TEST(lan_server_security) { // #462
    // A bogus huge chunk size is never read past the body (it used to copy the rest over and over).
    std::string chunked = "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    for (int i = 0; i < 2000; ++i) chunked += "ffffffffffffffff\r\n";
    CHECK(dnd::httpRequestBody(chunked).empty());
    // No Referer leaves a page with a player's secret link in its address.
    CHECK(dnd::httpResponseText({200, "text/html", "x"}).find("Referrer-Policy: no-referrer\r\n") != std::string::npos);
    // Big actions are refused, but for pictures.
    dnd::PlayerSheetSite site;
    site.party.push_back({"secret", "{}", "{}"});
    std::vector<dnd::PlayerAction> actions;
    const auto post = [&](const std::string& body) {
        return dnd::handlePlayerSiteRequest(
            "POST /c/secret/action HTTP/1.1\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body,
            "abcd2345", site, actions);
    };
    const std::string big(dnd::kMaxPlayerActionBytes, 'a');
    CHECK(post("{\"op\":\"notes\",\"text\":\"" + big + "\"}").body.find("too big") != std::string::npos);
    CHECK(actions.empty());
    CHECK(post("{\"op\":\"report\",\"note\":\"x\",\"picture\":\"" + big + "\"}").body == "{\"ok\":true}");
    CHECK(actions.size() == 1);
}
