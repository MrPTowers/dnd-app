#include "test_framework.h"

#include "core/symbiote_link.h"

TEST(symbiote_link_routes) {
    const std::string token = "abcdefgh2345";
    auto r = dnd::handleSymbioteRequest("GET /symbiote/abcdefgh2345/state HTTP/1.1\r\n\r\n", token, "{\"a\":1}");
    CHECK(r.response.status == 200 && r.response.body == "{\"a\":1}" && !r.event);
    CHECK(dnd::httpResponseText(r.response).find("Access-Control-Allow-Origin: *") != std::string::npos);
    r = dnd::handleSymbioteRequest(
        "POST /symbiote/abcdefgh2345/event HTTP/1.1\r\nContent-Length: 15\r\n\r\n{\"type\":\"ping\"}", token, "{}");
    CHECK(r.response.status == 204 && r.event && *r.event == "{\"type\":\"ping\"}");
    r = dnd::handleSymbioteRequest("OPTIONS /symbiote/abcdefgh2345/event HTTP/1.1\r\n\r\n", token, "{}");
    CHECK(r.response.status == 204 && r.response.allowAnyOrigin);
    // Wrong token, unknown path, wrong method, no token configured.
    r = dnd::handleSymbioteRequest("GET /symbiote/wrongtoken12/state HTTP/1.1\r\n\r\n", token, "{}");
    CHECK(r.response.status == 404 && !r.response.allowAnyOrigin);
    CHECK(
        dnd::handleSymbioteRequest("GET /symbiote/abcdefgh2345/other HTTP/1.1\r\n\r\n", token, "{}").response.status ==
        404);
    CHECK(
        dnd::handleSymbioteRequest("POST /symbiote/abcdefgh2345/state HTTP/1.1\r\n\r\n", token, "{}").response.status ==
        405);
    CHECK(dnd::handleSymbioteRequest("GET /symbiote//state HTTP/1.1\r\n\r\n", "", "{}").response.status == 404);
    // The reference map (#510): its picture, or a 404 when there's none.
    r = dnd::handleSymbioteRequest("GET /symbiote/abcdefgh2345/map?v=3 HTTP/1.1\r\n\r\n", token, "{}", "PNGDATA");
    CHECK(r.response.status == 200 && r.response.contentType == "image/png" && r.response.body == "PNGDATA");
    CHECK(dnd::handleSymbioteRequest("GET /symbiote/abcdefgh2345/map HTTP/1.1\r\n\r\n", token, "{}").response.status ==
          404);
    CHECK(dnd::httpRequestBody("GET / HTTP/1.1\r\n\r\nbody") == "body");
    const std::string t = dnd::newSymbioteToken();
    CHECK(t.size() == 12 && t != dnd::newSymbioteToken());
}

TEST(symbiote_link_server) {
    // A real round trip over 127.0.0.1 is covered by starting and stopping the server.
    dnd::SymbioteLink link;
    std::string error;
    CHECK(link.start("abcdefgh2345", error));
    CHECK(link.running() && link.port() >= dnd::kSymbiotePort && link.secondsSinceContact() < 0);
    link.stop();
    CHECK(!link.running());
}

TEST(http_chunked_body) {
    CHECK(dnd::httpRequestBody(
              "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nabcd\r\n2\r\nef\r\n0\r\n\r\n") == "abcdef");
    CHECK(dnd::httpRequestBody("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nab").empty());
}
