// Player pages in the cloud: the setup (deploying the Worker on the DM's Cloudflare account) and the
// sync with it. Requests run on background threads through the system curl; the UI thread only
// swaps data with them under a lock.

#include "ui/cloud_sync.h"

#include "core/config.h"
#include "core/http_client.h"
#include "core/invite.h"
#include "core/log.h"
#include "core/own_background.h"
#include "core/player_sheet.h"
#include "core/reports.h"
#include "core/storage.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/setup_window.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace MyApp {

namespace {

using json = nlohmann::json;

const char* kApi = "https://api.cloudflare.com/client/v4";

// ---- deploying the Worker --------------------------------------------------------------------------

struct Deploy {
    std::mutex mutex;
    std::string step;         // what it's doing now
    bool done = false;        // finished (look at error / url)
    std::string error;        // why it failed ("" = it worked)
    std::string warning;      // it worked, but something needs the DM
    std::string url, account; // the result
};

std::string cloudflareError(const dnd::HttpResult& r) {
    if (!r.error.empty()) return r.error;
    const json j = json::parse(r.body, nullptr, false);
    if (j.is_object() && j.contains("errors") && j["errors"].is_array() && !j["errors"].empty()) {
        const auto& e = j["errors"][0];
        return e.value("message", std::string("error")) + " (code " + std::to_string(e.value("code", 0)) + ")";
    }
    return "Cloudflare answered " + std::to_string(r.status);
}

json cloudflareResult(const dnd::HttpResult& r) {
    const json j = json::parse(r.body, nullptr, false);
    return j.is_object() && j.value("success", false) && j.contains("result") ? j["result"] : json();
}

// Runs on its own thread: account, workers.dev subdomain, upload, turn on the address, check it.
void runDeploy(const std::shared_ptr<Deploy>& d, const std::string& token, std::string account,
               const std::string& syncKey) {
    const auto step = [&d](const std::string& text) {
        const std::lock_guard<std::mutex> lock(d->mutex);
        d->step = text;
    };
    const auto fail = [&d](const std::string& text) {
        const std::lock_guard<std::mutex> lock(d->mutex);
        d->error = text;
        d->done = true;
    };
    const std::string auth = "Authorization: Bearer " + token;
    const auto get = [&auth](const std::string& url) { return dnd::httpRequest({"GET", url, {auth}, "", {}, 30}); };

    if (account.empty()) {
        step("Finding your Cloudflare account...");
        const auto r = get(std::string(kApi) + "/accounts");
        const json result = cloudflareResult(r);
        if (!result.is_array() || result.empty()) {
            fail("Couldn't read your account: " + cloudflareError(r) +
                 ". Check the token and that it has the \"Edit Cloudflare Workers\" permissions.");
            return;
        }
        account = result[0].value("id", std::string());
    }
    const std::string accountApi = std::string(kApi) + "/accounts/" + account;

    step("Finding your workers.dev address...");
    auto r = get(accountApi + "/workers/subdomain");
    std::string subdomain =
        cloudflareResult(r).is_object() ? cloudflareResult(r).value("subdomain", std::string()) : "";
    if (subdomain.empty()) {
        step("Making your workers.dev address...");
        const std::string wanted = "dnd-" + dnd::newCloudKey(8);
        r = dnd::httpRequest({"PUT",
                              accountApi + "/workers/subdomain",
                              {auth, "Content-Type: application/json"},
                              json{{"subdomain", wanted}}.dump(),
                              {},
                              30});
        if (!cloudflareResult(r).is_object()) {
            fail("Couldn't make a workers.dev address: " + cloudflareError(r));
            return;
        }
        subdomain = cloudflareResult(r).value("subdomain", wanted);
    }

    step("Uploading the player pages...");
    const auto source = dnd::readFile(dnd::resolveAssetPath("cloud/worker.mjs"));
    if (!source) {
        fail("The app's cloud/worker.mjs file is missing; reinstall the app.");
        return;
    }
    const std::string scriptApi = accountApi + "/workers/scripts/" + dnd::kCloudWorkerName;
    const auto upload = [&](bool migration) {
        return dnd::httpRequest({"PUT",
                                 scriptApi,
                                 {auth},
                                 "",
                                 {{"metadata", dnd::cloudWorkerMetadata(syncKey, migration), "application/json", ""},
                                  {"worker.mjs", *source, "application/javascript+module", "worker.mjs"}},
                                 60});
    };
    r = upload(true);
    if (!cloudflareResult(r).is_object() && cloudflareError(r).find("igration") != std::string::npos)
        r = upload(false); // already deployed once: the class exists
    if (!cloudflareResult(r).is_object()) {
        fail("Couldn't upload the Worker: " + cloudflareError(r));
        return;
    }

    step("Turning on the address...");
    r = dnd::httpRequest({"POST",
                          scriptApi + "/subdomain",
                          {auth, "Content-Type: application/json"},
                          R"({"enabled":true,"previews_enabled":false})",
                          {},
                          30});
    std::string warning;
    if (r.status != 200)
        warning = "Cloudflare didn't confirm the workers.dev address (" + cloudflareError(r) +
                  "). If player links don't open, turn on \"workers.dev\" for the dnd-toolbox Worker in the "
                  "Cloudflare dashboard (Workers & Pages, dnd-toolbox, Settings, Domains & Routes).";

    const std::string url = dnd::cloudWorkerUrl(subdomain);
    step("Checking the address (a new one can take a minute)...");
    bool reachable = false;
    for (int i = 0; i < 12 && !reachable; ++i) {
        const auto check = dnd::httpRequest({"GET", url + "api/version", {}, "", {}, 15});
        reachable = check.status == 200 && check.body.find("version") != std::string::npos;
        if (!reachable) std::this_thread::sleep_for(std::chrono::seconds(5));
    }
    if (!reachable && warning.empty())
        warning = "The address doesn't answer yet. New workers.dev addresses can take a few minutes; the app "
                  "keeps trying.";
    const std::lock_guard<std::mutex> lock(d->mutex);
    d->url = url;
    d->account = account;
    d->warning = warning;
    d->done = true;
}

// ---- syncing -----------------------------------------------------------------------------------------

struct Sync {
    std::string base; // https://.../p/<key>/
    std::string syncKey;
    std::atomic<bool> running{true};
    std::atomic<bool> reachable{false};
    std::atomic<bool> pageDelivered{false}; // the Worker has this run's page (sent until it does)
    std::mutex mutex;
    std::condition_variable wake;
    std::string pending; // next push body
    bool hasPending = false;
    bool pendingHasPage = false;
    std::size_t pendingLevelUp = 0;               // hash of the level-up data in `pending` (0 = none)
    std::atomic<std::size_t> levelUpDelivered{0}; // hash of the level-up data the Worker has
    std::size_t pendingPortraits = 0;             // the same for the portraits
    std::atomic<std::size_t> portraitsDelivered{0};
    std::vector<dnd::CloudAction> actions; // pulled, not yet taken
    long long applied = 0, fetched = 0;    // what the app applied / already has
    std::string lastError;
};

dnd::HttpResult post(const Sync& s, const std::string& path, const std::string& body, int timeout) {
    return dnd::httpRequest(
        {"POST", s.base + path, {"X-Sync-Key: " + s.syncKey, "Content-Type: application/json"}, body, {}, timeout});
}

void note(Sync& s, const dnd::HttpResult& r) {
    const bool ok = r.status == 200;
    if (ok != s.reachable.load()) {
        if (!ok) dnd::log::warning("Cloud sync: " + (r.error.empty() ? "status " + std::to_string(r.status) : r.error));
        s.reachable = ok;
    }
}

void pullLoop(const std::shared_ptr<Sync>& s) {
    while (s->running) {
        long long ack = 0, after = 0;
        {
            const std::lock_guard<std::mutex> lock(s->mutex);
            ack = s->applied;
            after = s->fetched;
        }
        const auto r = post(*s, "api/pull", json{{"ack", ack}, {"after", after}, {"wait", true}}.dump(), 35);
        note(*s, r);
        auto actions = r.status == 200 ? dnd::parseCloudPull(r.body) : std::nullopt;
        // A player's own background picture (#428) waits in the Worker by its upload id: fetch it into the action.
        if (actions)
            for (auto& a : *actions) {
                if (a.seq <= after || !(dnd::isLookUploadAction(a.body) || dnd::isReportAction(a.body))) continue;
                json body = json::parse(a.body, nullptr, false);
                if (!body.is_object() || !body.contains("upload")) continue;
                const auto u = post(*s, "api/upload", json{{"upload", body["upload"]}}.dump(), 60);
                const json got = u.status == 200 ? json::parse(u.body, nullptr, false) : json();
                if (got.is_object() && got.contains("data") && got["data"].is_string())
                    body[dnd::isReportAction(a.body) ? "picture" : "data"] =
                        "data:image/jpeg;base64," + got["data"].get<std::string>(); // a report's picture (#461)
                a.body = body.dump();
            }
        if (!actions) {
            std::unique_lock<std::mutex> lock(s->mutex);
            s->wake.wait_for(lock, std::chrono::seconds(5), [&s] { return !s->running; });
            continue;
        }
        const std::lock_guard<std::mutex> lock(s->mutex);
        for (const auto& a : *actions)
            if (a.seq > s->fetched) {
                s->actions.push_back(a);
                s->fetched = a.seq;
            }
    }
}

void pushLoop(const std::shared_ptr<Sync>& s) {
    while (s->running) {
        std::string body;
        bool withPage = false;
        std::size_t levelUp = 0, portraits = 0;
        {
            std::unique_lock<std::mutex> lock(s->mutex);
            s->wake.wait(lock, [&s] { return !s->running || s->hasPending; });
            if (!s->running) return;
            body = std::move(s->pending);
            withPage = s->pendingHasPage;
            levelUp = s->pendingLevelUp;
            portraits = s->pendingPortraits;
            s->hasPending = false;
        }
        const auto r = post(*s, "api/push", body, 30);
        note(*s, r);
        if (r.status == 200 && withPage) s->pageDelivered = true;
        if (r.status == 200 && levelUp) s->levelUpDelivered = levelUp;
        if (r.status == 200 && portraits) s->portraitsDelivered = portraits;
        if (r.status != 200) {
            std::unique_lock<std::mutex> lock(s->mutex);
            if (!s->hasPending) { // try again with this, unless something newer came
                s->pending = std::move(body);
                s->pendingHasPage = withPage;
                s->pendingLevelUp = levelUp;
                s->pendingPortraits = portraits;
                s->hasPending = true;
            }
            s->wake.wait_for(lock, std::chrono::seconds(5), [&s] { return !s->running; });
        }
    }
}

struct CloudState {
    std::shared_ptr<Sync> sync; // the open campaign's sync, if any
    std::string campaign;       // its folder
    std::string key, code;      // its campaign key and shared-page code
    std::size_t partyHash = 0, viewHash = 0;
    std::string viewJson = "{}";
    std::string inviteJson;                     // core/invite.h ("" = invites off)
    std::shared_ptr<const std::string> levelUp; // core/level_up.h
    std::size_t levelUpHash = 0;
    std::shared_ptr<const std::string> portraits; // dnd::portraitsJson()
    std::size_t portraitsHash = 0;
    std::shared_ptr<Deploy> deploy; // a setup or update running
    bool versionChecked = false;
    char tokenInput[256] = {};
};

std::atomic<bool> cloudUpdateWanted{false}; // set by the version check thread

CloudState& cloud() {
    static CloudState s;
    return s;
}

void stopSync() {
    CloudState& c = cloud();
    if (!c.sync) return;
    c.sync->running = false;
    c.sync->wake.notify_all();
    c.sync.reset(); // its threads end once their request returns
}

// The campaign's key and shared-page code, made on first use.
void campaignKeys(const std::string& folder, std::string& key, std::string& code) {
    json all = json::parse(settings().cloudCampaigns, nullptr, false);
    if (!all.is_object()) all = json::object();
    json& entry = all[folder];
    if (!entry.is_object() || entry.value("key", std::string()).empty()) {
        entry = {{"key", dnd::newCloudKey(16)}, {"code", dnd::newCloudKey(12)}};
        settings().cloudCampaigns = all.dump();
        saveSettings();
    }
    key = entry.value("key", std::string());
    code = entry.value("code", std::string());
}

bool deployRunning() {
    const auto& deploy = cloud().deploy;
    if (!deploy) return false;
    const std::lock_guard<std::mutex> lock(deploy->mutex);
    return !deploy->done;
}

void startDeploy() {
    CloudState& c = cloud();
    if (c.deploy && !c.deploy->done) return;
    if (settings().cloudSyncKey.empty()) {
        settings().cloudSyncKey = dnd::newCloudKey(32);
        saveSettings();
    }
    c.deploy = std::make_shared<Deploy>();
    std::thread(runDeploy, c.deploy, settings().cloudToken, settings().cloudAccount, settings().cloudSyncKey).detach();
}

} // namespace

bool CloudSyncActive() { return cloud().sync != nullptr; }
bool CloudSyncReachable() { return cloud().sync && cloud().sync->reachable; }

std::string CloudPlayerBaseUrl() { return cloud().sync ? cloud().sync->base : ""; }

void CloudSyncTick() {
    CloudState& c = cloud();
    if (c.deploy) {
        bool done = false;
        std::string error, warning, url, account;
        {
            const std::lock_guard<std::mutex> lock(c.deploy->mutex);
            done = c.deploy->done;
            error = c.deploy->error;
            warning = c.deploy->warning;
            url = c.deploy->url;
            account = c.deploy->account;
        }
        if (done && !url.empty() && settings().cloudUrl != url) {
            const bool first = settings().cloudUrl.empty();
            settings().cloudUrl = url;
            settings().cloudAccount = account;
            saveSettings();
            dnd::log::info("Player pages deployed to " + url);
            Toast(first ? "Player pages are online: player links now work anywhere" : "Player pages updated",
                  ToastKind::Success);
            stopSync(); // restart on the new address
        }
    }
    if (cloudUpdateWanted.exchange(false)) startDeploy();
    const dnd::Settings& st = settings();
    const bool wanted = !st.cloudUrl.empty() && !st.cloudPaused && !st.cloudSyncKey.empty() && campaigns().active() &&
                        !dnd::cloudCampaignPaused(st.cloudCampaigns, st.campaignFolder);
    if (!wanted) {
        stopSync();
        return;
    }
    if (!c.sync || c.campaign != st.campaignFolder) {
        stopSync();
        c.campaign = st.campaignFolder;
        campaignKeys(c.campaign, c.key, c.code);
        auto s = std::make_shared<Sync>();
        s->base = st.cloudUrl + "p/" + c.key + "/";
        s->syncKey = st.cloudSyncKey;
        c.sync = s;
        c.partyHash = c.viewHash = 0;
        std::thread(pullLoop, s).detach();
        std::thread(pushLoop, s).detach();
    }
    // Once per run: an app update may bring a newer Worker.
    if (!c.versionChecked && !st.cloudToken.empty()) {
        c.versionChecked = true;
        const auto source = dnd::readFile(dnd::resolveAssetPath("cloud/worker.mjs"));
        const int bundled = source ? dnd::cloudWorkerVersion(*source) : 0;
        std::thread([url = st.cloudUrl, bundled] {
            const auto r = dnd::httpRequest({"GET", url + "api/version", {}, "", {}, 20});
            const json j = json::parse(r.body, nullptr, false);
            if (r.status == 200 && j.is_object() && j.value("version", 0) < bundled) {
                dnd::log::info("Updating the player pages Worker to version " + std::to_string(bundled));
                cloudUpdateWanted = true; // the UI thread starts it
            }
        }).detach();
    }
}

void CloudPublishParty(const std::vector<dnd::PartySheet>& party, const std::string& feedJson) {
    CloudState& c = cloud();
    if (!c.sync) return;
    std::size_t hash = std::hash<std::string>{}(feedJson);
    for (const auto& m : party) hash = hash * 31 + std::hash<std::string>{}(m.token + m.ownerJson + m.publicJson);
    const std::size_t viewHash = std::hash<std::string>{}(c.viewJson + "|" + c.inviteJson);
    const bool withPage = !c.sync->pageDelivered;
    const bool withLevelUp = c.levelUp && c.levelUpHash != c.sync->levelUpDelivered;
    const bool withPortraits = c.portraits && c.portraitsHash != c.sync->portraitsDelivered;
    if (hash == c.partyHash && viewHash == c.viewHash && !withPage && !withLevelUp && !withPortraits) return;
    c.partyHash = hash;
    c.viewHash = viewHash;
    dnd::CloudPush push;
    {
        const std::lock_guard<std::mutex> lock(c.sync->mutex);
        push.applied = c.sync->applied;
    }
    push.party = party;
    push.feedJson = feedJson;
    push.viewJson = c.viewJson;
    push.inviteJson = c.inviteJson;
    if (withPage) {
        push.page = dnd::playerPageHtml();
        push.joinPage = dnd::joinPageHtml();
        push.icon = dnd::playerPageIconBase64();
        static const std::string backgrounds = dnd::playerPageBackgroundsJson(); // about 1.3 MB, made once
        push.backgroundsJson = backgrounds;
        push.code = c.code;
    }
    if (withLevelUp) push.levelUpJson = *c.levelUp;
    if (withPortraits) push.portraitsJson = *c.portraits;
    const std::lock_guard<std::mutex> lock(c.sync->mutex);
    c.sync->pending = dnd::cloudPushJson(push);
    c.sync->pendingHasPage = withPage;
    c.sync->pendingLevelUp = withLevelUp ? c.levelUpHash : 0;
    c.sync->pendingPortraits = withPortraits ? c.portraitsHash : 0;
    c.sync->hasPending = true;
    c.sync->wake.notify_all();
}

void CloudPublishView(const std::string& viewJson) { cloud().viewJson = viewJson; }
void CloudPublishInvite(const std::string& inviteJson) { cloud().inviteJson = inviteJson; }

void CloudPublishPortraits(std::shared_ptr<const std::string> json) {
    CloudState& c = cloud();
    c.portraitsHash = json ? std::max<std::size_t>(1, std::hash<std::string>{}(*json)) : 0;
    c.portraits = std::move(json);
}

void CloudPublishLevelUp(std::shared_ptr<const std::string> json) {
    CloudState& c = cloud();
    c.levelUpHash = json ? std::max<std::size_t>(1, std::hash<std::string>{}(*json)) : 0;
    c.levelUp = std::move(json);
}

std::vector<dnd::CloudAction> TakeCloudActions() {
    CloudState& c = cloud();
    if (!c.sync) return {};
    const std::lock_guard<std::mutex> lock(c.sync->mutex);
    return std::exchange(c.sync->actions, {});
}

void CloudActionsApplied(long long seq) {
    CloudState& c = cloud();
    if (!c.sync) return;
    const std::lock_guard<std::mutex> lock(c.sync->mutex);
    c.sync->applied = std::max(c.sync->applied, seq);
}

void DrawCloudTokenField() {
    CloudState& c = cloud();
    dnd::Settings& st = settings();
    const Palette& p = palette();
    const bool running = deployRunning();
    // At most 22 em; on a narrow card it takes what Set up leaves, and Set up wraps below past 12 em.
    const float setUpW = ui::ButtonWidth(ICON_FA_CLOUD_ARROW_UP "  Set up");
    const float em = ImGui::GetFontSize(), avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(
        std::min(avail, std::clamp(avail - setUpW - ImGui::GetStyle().ItemSpacing.x, em * 12, em * 22)));
    ImGui::InputTextWithHint("##cloud_token", "Cloudflare API token", c.tokenInput, sizeof(c.tokenInput),
                             ImGuiInputTextFlags_Password);
    ui::FlowSameLine(setUpW);
    ImGui::BeginDisabled(running || c.tokenInput[0] == '\0');
    if (ui::PrimaryButton(ICON_FA_CLOUD_ARROW_UP "  Set up")) {
        st.cloudToken = c.tokenInput;
        st.cloudAccount.clear();
        saveSettings();
        startDeploy();
    }
    ImGui::EndDisabled();
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("The token is kept in this app's settings so it can update the pages with new versions of "
                       "the app. Cloudflare's free plan is plenty for a party.");
    ImGui::PopStyleColor();
}

void DrawCloudProgress() {
    const auto& deploy = cloud().deploy;
    if (!deploy) return;
    const Palette& p = palette();
    bool running = false;
    std::string step, error, warning;
    {
        const std::lock_guard<std::mutex> lock(deploy->mutex);
        running = !deploy->done;
        step = deploy->step;
        error = deploy->error;
        warning = deploy->warning;
    }
    if (running) ImGui::TextColored(p.accent, ICON_FA_SPINNER "  %s", step.c_str());
    if (!error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, p.danger);
        ImGui::TextWrapped("%s", error.c_str());
        ImGui::PopStyleColor();
    }
    if (!warning.empty() && !CloudSyncReachable()) { // setup's worries are over once the pages answer
        ImGui::PushStyleColor(ImGuiCol_Text, p.warning);
        ImGui::TextWrapped("%s", warning.c_str());
        ImGui::PopStyleColor();
    }
}

void DrawCloudSettings() {
    dnd::Settings& st = settings();
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("Players open and edit their sheets any time, even while this app is closed, like D&D Beyond. "
                       "The sheets live on your own free Cloudflare account; edits made while the app is closed come "
                       "in the next time you open the campaign.");
    ImGui::PopStyleColor();

    const bool running = deployRunning();

    if (st.cloudUrl.empty()) {
        if (ui::Button(ICON_FA_CIRCLE_QUESTION "  Show me how")) OpenSetupCloudGuide();
        ui::Tooltip("The same steps with pictures");
        ImGui::TextWrapped("1. Make a free account at cloudflare.com (or sign in).");
        ImGui::TextWrapped("2. Create an API token with the \"Edit Cloudflare Workers\" template.");
        if (ui::Button(ICON_FA_UP_RIGHT_FROM_SQUARE "  Open the API tokens page"))
            OpenExternal("https://dash.cloudflare.com/profile/api-tokens");
        ImGui::TextWrapped("3. Paste the token here and press Set up.");
        DrawCloudTokenField();
    } else {
        ImGui::TextColored(p.success, ICON_FA_CLOUD "  Player pages are online");
        ImGui::SameLine();
        ui::UrlLink(st.cloudUrl);
        if (CloudSyncActive())
            ImGui::TextColored(CloudSyncReachable() ? p.success : p.warning, "%s",
                               CloudSyncReachable() ? ICON_FA_CIRCLE_CHECK "  Syncing this campaign"
                                                    : ICON_FA_TRIANGLE_EXCLAMATION "  Can't reach the pages right now");
        else if (st.cloudPaused)
            ui::WrapText(p.textMuted, "Paused: players still see the last sheets, and their changes wait.");
        else if (!campaigns().active())
            ImGui::TextColored(p.textMuted, "Open a campaign to sync it.");
        for (const auto& folder : dnd::pausedCloudCampaigns(st.cloudCampaigns)) { // moved to another computer (#405)
            ImGui::PushID(folder.c_str());
            ui::WrapText(p.warning, ICON_FA_PAUSE "  " + folder.substr(folder.rfind('/') + 1) +
                                        " is paused on this computer: another one keeps its player pages.");
            if (ui::Button("Sync it here again"))
                ui::RequestConfirm("Sync this campaign here again?",
                                   "Two computers syncing one campaign take players' changes from each other. Pause it "
                                   "on the other computer first.",
                                   "Sync here", [folder] { SetCloudCampaignPaused(folder, false); });
            ImGui::PopID();
        }
        if (ImGui::Checkbox("Pause syncing", &st.cloudPaused)) saveSettings();
        ui::Tooltip("Stop sending sheets and taking players' changes (they wait in the cloud)");
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_ROTATE "  Update the pages"));
        ImGui::BeginDisabled(running || st.cloudToken.empty());
        if (ui::Button(ICON_FA_ROTATE "  Update the pages")) startDeploy();
        ImGui::EndDisabled();
        ui::Tooltip("Upload this app's version of the player pages again");
        ui::FlowSameLine(ui::ButtonWidth("Disconnect"));
        if (ui::Button("Disconnect"))
            ui::RequestConfirm("Disconnect the player pages?",
                               "This app stops syncing and forgets the token. Player links that point to the cloud "
                               "stop updating; the Worker stays on your Cloudflare account until you delete it there.",
                               "Disconnect", [] {
                                   dnd::Settings& s = settings();
                                   s.cloudToken.clear();
                                   s.cloudAccount.clear();
                                   s.cloudUrl.clear();
                                   saveSettings();
                                   stopSync();
                               });
        if (st.cloudToken.empty()) { // came with a campaign from another computer, which never sends its token
            ui::WrapText(p.textMuted, "This computer has no Cloudflare token: syncing works, but it can't update the "
                                      "pages with new versions of the app. Paste one to allow that.");
            CloudState& c = cloud();
            const float saveW = ui::ButtonWidth("Save token"), em = ImGui::GetFontSize();
            const float avail = ImGui::GetContentRegionAvail().x;
            ImGui::SetNextItemWidth(
                std::min(avail, std::clamp(avail - saveW - ImGui::GetStyle().ItemSpacing.x, em * 12, em * 22)));
            ImGui::InputTextWithHint("##cloud_token", "Cloudflare API token", c.tokenInput, sizeof(c.tokenInput),
                                     ImGuiInputTextFlags_Password);
            ui::FlowSameLine(saveW);
            ImGui::BeginDisabled(running || c.tokenInput[0] == '\0');
            if (ui::Button("Save token")) {
                st.cloudToken = c.tokenInput;
                saveSettings();
                startDeploy();
            }
            ImGui::EndDisabled();
        }
    }
    DrawCloudProgress();
}

bool CloudCampaignPaused(const std::string& folder) {
    return dnd::cloudCampaignPaused(settings().cloudCampaigns, folder);
}

void SetCloudCampaignPaused(const std::string& folder, bool paused) {
    settings().cloudCampaigns = dnd::withCloudCampaignPaused(settings().cloudCampaigns, folder, paused);
    saveSettings();
}

std::string CloudKeysOf(const std::vector<std::string>& folders) {
    std::string key, code;
    for (const auto& f : folders) campaignKeys(f, key, code);
    return dnd::cloudCampaignsOf(settings().cloudCampaigns, folders);
}

// ---- the campaigns that aren't open (#469) ----------------------------------------------------------------

namespace {
struct OtherSync {
    std::shared_ptr<Sync> sync;
    std::string key, code;
    std::size_t partyHash = 0;
};
std::map<std::string, OtherSync>& otherSyncs() {
    static std::map<std::string, OtherSync> m;
    return m;
}
void stopOther(OtherSync& o) {
    if (!o.sync) return;
    o.sync->running = false;
    o.sync->wake.notify_all();
    o.sync.reset();
}
} // namespace

void CloudSyncCampaigns(const std::vector<std::string>& folders) {
    const dnd::Settings& st = settings();
    const bool wanted = !st.cloudUrl.empty() && !st.cloudPaused && !st.cloudSyncKey.empty();
    auto& m = otherSyncs();
    for (auto it = m.begin(); it != m.end();) {
        const bool keep = wanted && !dnd::cloudCampaignPaused(st.cloudCampaigns, it->first) &&
                          std::find(folders.begin(), folders.end(), it->first) != folders.end() && it->second.sync &&
                          it->second.sync->base.rfind(st.cloudUrl, 0) == 0;
        if (keep) {
            ++it;
            continue;
        }
        stopOther(it->second);
        it = m.erase(it);
    }
    if (!wanted) return;
    for (const auto& folder : folders) {
        if (m.count(folder) || dnd::cloudCampaignPaused(st.cloudCampaigns, folder)) continue;
        OtherSync o;
        campaignKeys(folder, o.key, o.code);
        o.sync = std::make_shared<Sync>();
        o.sync->base = st.cloudUrl + "p/" + o.key + "/";
        o.sync->syncKey = st.cloudSyncKey;
        std::thread(pullLoop, o.sync).detach();
        std::thread(pushLoop, o.sync).detach();
        m.emplace(folder, std::move(o));
    }
}

void CloudPublishCampaign(const std::string& folder, const std::vector<dnd::PartySheet>& party,
                          const std::string& feedJson) {
    auto it = otherSyncs().find(folder);
    if (it == otherSyncs().end() || !it->second.sync) return;
    OtherSync& o = it->second;
    const CloudState& c = cloud();
    std::size_t hash = std::hash<std::string>{}(feedJson);
    for (const auto& m : party) hash = hash * 31 + std::hash<std::string>{}(m.token + m.ownerJson + m.publicJson);
    const bool withPage = !o.sync->pageDelivered;
    const bool withLevelUp = c.levelUp && c.levelUpHash != o.sync->levelUpDelivered;
    const bool withPortraits = c.portraits && c.portraitsHash != o.sync->portraitsDelivered;
    if (hash == o.partyHash && !withPage && !withLevelUp && !withPortraits) return;
    o.partyHash = hash;
    dnd::CloudPush push;
    {
        const std::lock_guard<std::mutex> lock(o.sync->mutex);
        push.applied = o.sync->applied;
    }
    push.party = party;
    push.feedJson = feedJson;
    push.viewJson = "{}"; // no table: that's the open campaign's
    if (withPage) {
        push.page = dnd::playerPageHtml();
        push.joinPage = dnd::joinPageHtml();
        push.icon = dnd::playerPageIconBase64();
        static const std::string backgrounds = dnd::playerPageBackgroundsJson();
        push.backgroundsJson = backgrounds;
        push.code = o.code;
    }
    if (withLevelUp) push.levelUpJson = *c.levelUp;
    if (withPortraits) push.portraitsJson = *c.portraits;
    const std::lock_guard<std::mutex> lock(o.sync->mutex);
    o.sync->pending = dnd::cloudPushJson(push);
    o.sync->pendingHasPage = withPage;
    o.sync->pendingLevelUp = withLevelUp ? c.levelUpHash : 0;
    o.sync->pendingPortraits = withPortraits ? c.portraitsHash : 0;
    o.sync->hasPending = true;
    o.sync->wake.notify_all();
}

std::vector<dnd::CloudAction> TakeCloudCampaignActions(const std::string& folder) {
    auto it = otherSyncs().find(folder);
    if (it == otherSyncs().end() || !it->second.sync) return {};
    const std::lock_guard<std::mutex> lock(it->second.sync->mutex);
    return std::exchange(it->second.sync->actions, {});
}

void CloudCampaignActionsApplied(const std::string& folder, long long seq) {
    auto it = otherSyncs().find(folder);
    if (it == otherSyncs().end() || !it->second.sync) return;
    const std::lock_guard<std::mutex> lock(it->second.sync->mutex);
    it->second.sync->applied = std::max(it->second.sync->applied, seq);
}

void CloudShutCampaign(const std::string& folder) {
    auto& m = otherSyncs();
    if (auto it = m.find(folder); it != m.end()) {
        stopOther(it->second);
        m.erase(it);
    }
    const dnd::Settings& st = settings();
    if (st.cloudUrl.empty() || st.cloudSyncKey.empty()) return;
    if (dnd::cloudCampaignPaused(st.cloudCampaigns, folder)) return; // another computer serves them
    std::string key, code;
    campaignKeys(folder, key, code);
    // An empty party: every player link of the campaign stops working (the page says so). Sent once, off the UI.
    dnd::CloudPush push;
    push.party = std::vector<dnd::PartySheet>{};
    push.feedJson = "[]";
    push.viewJson = "{}";
    auto s = std::make_shared<Sync>();
    s->base = st.cloudUrl + "p/" + key + "/";
    s->syncKey = st.cloudSyncKey;
    std::thread([s, body = dnd::cloudPushJson(push)] {
        const auto r = post(*s, "api/push", body, 30);
        if (r.status != 200) dnd::log::warning("Couldn't turn off the campaign's player links online: " + r.error);
    }).detach();
}

} // namespace MyApp
