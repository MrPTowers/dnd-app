#include "test_framework.h"

#include "core/tunnel.h"

TEST(tunnel_address) {
    const std::string log = "2026-12-02T10:00:00Z INF Requesting new quick Tunnel on trycloudflare.com...\n"
                            "2026-12-02T10:00:01Z INF +----------------------------------------------------+\n"
                            "2026-12-02T10:00:01Z INF |  https://brave-otter-lake-42.trycloudflare.com     |\n";
    CHECK(dnd::tunnelAddressFromLog(log) == std::string("https://brave-otter-lake-42.trycloudflare.com"));
    CHECK(!dnd::tunnelAddressFromLog("INF Requesting new quick Tunnel on trycloudflare.com...\n"));
    CHECK(!dnd::tunnelAddressFromLog("POST https://api.trycloudflare.com/tunnel\n"));
    const auto cmd = dnd::cloudflaredCommand("cloudflared", 8650);
    CHECK(cmd.size() == 5 && cmd[4] == "http://localhost:8650");
    CHECK(dnd::tunnelFailureFromLog("INF Requesting\nquick tunnel provisioning failed with status 429: x\n")
              .find("busy") != std::string::npos);
    CHECK(dnd::tunnelFailureFromLog("INF a\nERR something broke\nINF b\n") == "ERR something broke");
    CHECK(dnd::tunnelFailureFromLog("INF all good\n").empty());
}
