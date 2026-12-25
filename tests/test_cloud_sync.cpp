#include "test_framework.h"

#include "core/cloud_sync.h"
#include "core/http_client.h"
#include "core/storage.h"

TEST(cloud_sync_formats) {
    CHECK(dnd::cloudWorkerUrl("brave-owl") == "https://dnd-toolbox.brave-owl.workers.dev/");
    CHECK(dnd::cloudWorkerVersion("const A = 1;\nexport const VERSION = 12;\n") == 12);
    CHECK(dnd::cloudWorkerVersion("nothing") == 0);
    const std::string first = dnd::cloudWorkerMetadata("k3y", true);
    CHECK(first.find(R"("main_module":"worker.mjs")") != std::string::npos);
    CHECK(first.find(R"("class_name":"Party")") != std::string::npos);
    CHECK(first.find(R"("name":"SYNC_KEY","text":"k3y","type":"secret_text")") != std::string::npos);
    CHECK(first.find(R"("new_sqlite_classes":["Party"])") != std::string::npos);
    CHECK(dnd::cloudWorkerMetadata("k3y", false).find("migrations") == std::string::npos);
    const std::string a = dnd::newCloudKey(20);
    CHECK(a.size() == 20 && a != dnd::newCloudKey(20));

    dnd::CloudPush push;
    push.applied = 7;
    CHECK(dnd::cloudPushJson(push) == R"({"applied":7})");
    push.levelUpJson = R"({"classes":[]})";
    CHECK(dnd::cloudPushJson(push) == R"({"applied":7,"levelUp":{"classes":[]}})");
    push.levelUpJson.reset();
    push.portraitsJson = R"({"Ash":"data:x"})";
    CHECK(dnd::cloudPushJson(push) == R"({"applied":7,"portraits":{"Ash":"data:x"}})");
    push.portraitsJson.reset();
    push.party = std::vector<dnd::PartySheet>{{"tok", R"({"a":1})", R"({"a":2})"}, {"", "", R"({"b":1})"}};
    push.feedJson = "[]";
    push.page = "<p>\"hi\"</p>";
    CHECK(
        dnd::cloudPushJson(push) ==
        R"({"applied":7,"members":[{"token":"tok","owner":{"a":1},"public":{"a":2}},{"token":"","owner":null,"public":{"b":1}}],"feed":[],"page":"<p>\"hi\"</p>"})");

    const auto pulled = dnd::parseCloudPull(
        R"({"actions":[{"seq":3,"token":"tok","body":"{\"op\":\"damage\",\"amount\":2}","offline":true,"rolled":""},{"seq":"x"}],"seq":3})");
    CHECK(pulled && pulled->size() == 1 && (*pulled)[0].seq == 3 && (*pulled)[0].offline &&
          (*pulled)[0].body == R"({"op":"damage","amount":2})");
    CHECK(!dnd::parseCloudPull("nope") && !dnd::parseCloudPull("{}"));
}

TEST(cloud_worker_source_is_bundled) {
    const auto source = dnd::readFile(std::string(DND_ASSETS_DIR) + "/cloud/worker.mjs");
    CHECK(source && dnd::cloudWorkerVersion(*source) >= 1);
}

TEST(http_status_from_headers) {
    CHECK(dnd::httpStatusFromHeaders("HTTP/1.1 100 Continue\r\n\r\nHTTP/2 404 \r\ncontent-type: x\r\n") == 404);
    CHECK(dnd::httpStatusFromHeaders("") == 0);
}

TEST(cloud_campaign_pause_and_keys) {
    const std::string all = R"({"A/Bell":{"key":"k1","code":"c1"},"A/Other":{"key":"k2","code":"c2"}})";
    const std::string paused = dnd::withCloudCampaignPaused(all, "A/Bell", true);
    CHECK(dnd::cloudCampaignPaused(paused, "A/Bell") && !dnd::cloudCampaignPaused(paused, "A/Other"));
    CHECK(dnd::pausedCloudCampaigns(paused) == std::vector<std::string>{"A/Bell"});
    CHECK(paused.find("k1") != std::string::npos); // its keys stay
    CHECK(!dnd::cloudCampaignPaused(dnd::withCloudCampaignPaused(paused, "A/Bell", false), "A/Bell"));
    CHECK(!dnd::cloudCampaignPaused("", "A/Bell") && !dnd::cloudCampaignPaused("nonsense \"paused\"", "A/Bell"));
    CHECK(dnd::cloudCampaignsOf(paused, {"A/Bell", "none"}) == R"({"A/Bell":{"code":"c1","key":"k1"}})");
    // Coming back: the keys from the export win and the pause here is over.
    const std::string back = dnd::mergeCloudCampaigns(paused, R"({"A/Bell":{"key":"k9","code":"c9"}})");
    CHECK(!dnd::cloudCampaignPaused(back, "A/Bell") && back.find("k9") != std::string::npos);
    CHECK(back.find("k2") != std::string::npos);
    CHECK(dnd::mergeCloudCampaigns("", R"({"X":{"key":"../evil?","code":"c"},"Y":3})") == "{}");
}
