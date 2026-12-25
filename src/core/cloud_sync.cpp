#include "core/cloud_sync.h"

#include <nlohmann/json.hpp>

#include <random>
#include <regex>

namespace dnd {

using json = nlohmann::json;

std::string cloudWorkerUrl(const std::string& subdomain) {
    return std::string("https://") + kCloudWorkerName + "." + subdomain + ".workers.dev/";
}

int cloudWorkerVersion(const std::string& source) {
    static const std::regex re(R"(export const VERSION = (\d+);)");
    std::smatch m;
    return std::regex_search(source, m, re) ? std::stoi(m[1].str()) : 0;
}

std::string cloudWorkerMetadata(const std::string& syncKey, bool withMigration) {
    json meta{
        {"main_module", "worker.mjs"},
        {"compatibility_date", "2025-04-01"},
        {"bindings", json::array({{{"type", "durable_object_namespace"}, {"name", "PARTY"}, {"class_name", "Party"}},
                                  {{"type", "secret_text"}, {"name", "SYNC_KEY"}, {"text", syncKey}}})}};
    if (withMigration) meta["migrations"] = {{"new_tag", "v1"}, {"new_sqlite_classes", json::array({"Party"})}};
    return meta.dump();
}

std::string newCloudKey(std::size_t length) {
    static const char kChars[] = "abcdefghijkmnpqrstuvwxyz23456789";
    std::random_device device;
    std::uniform_int_distribution<std::size_t> pick(0, sizeof(kChars) - 2);
    std::string key;
    for (std::size_t i = 0; i < length; ++i) key += kChars[pick(device)];
    return key;
}

std::string cloudPushJson(const CloudPush& push) {
    // Sheets, feed and view are already JSON: pasted in rather than parsed again.
    std::string out = "{\"applied\":" + std::to_string(push.applied);
    if (push.party) {
        out += ",\"members\":[";
        bool first = true;
        for (const auto& m : *push.party) {
            if (!first) out += ',';
            first = false;
            out += "{\"token\":" + json(m.token).dump() + ",\"owner\":" + (m.ownerJson.empty() ? "null" : m.ownerJson) +
                   ",\"public\":" + m.publicJson + "}";
        }
        out += ']';
    }
    if (push.feedJson) out += ",\"feed\":" + *push.feedJson;
    if (push.viewJson) out += ",\"view\":" + *push.viewJson;
    if (push.page) out += ",\"page\":" + json(*push.page).dump();
    if (push.code) out += ",\"code\":" + json(*push.code).dump();
    if (push.levelUpJson) out += ",\"levelUp\":" + *push.levelUpJson;
    if (push.portraitsJson) out += ",\"portraits\":" + *push.portraitsJson;
    if (push.inviteJson) out += ",\"invite\":" + (push.inviteJson->empty() ? std::string("null") : *push.inviteJson);
    if (push.joinPage) out += ",\"joinPage\":" + json(*push.joinPage).dump();
    if (push.icon) out += ",\"icon\":" + json(*push.icon).dump();
    if (push.backgroundsJson) out += ",\"backgrounds\":" + *push.backgroundsJson;
    return out + "}";
}

std::optional<std::vector<CloudAction>> parseCloudPull(const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    if (!j.is_object() || !j.contains("actions") || !j["actions"].is_array()) return std::nullopt;
    std::vector<CloudAction> out;
    for (const auto& a : j["actions"]) {
        if (!a.is_object() || !a.contains("seq") || !a["seq"].is_number_integer()) continue;
        CloudAction action;
        action.seq = a["seq"].get<long long>();
        action.token = a.value("token", std::string());
        action.body = a.value("body", std::string());
        action.rolled = a.value("rolled", std::string());
        action.offline = a.value("offline", false);
        out.push_back(std::move(action));
    }
    return out;
}

namespace {
nlohmann::json campaignMap(const std::string& text) {
    nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    return j.is_object() ? j : nlohmann::json::object();
}
bool isPaused(const nlohmann::json& entry) {
    const auto it = entry.is_object() ? entry.find("paused") : entry.end();
    return entry.is_object() && it != entry.end() && it->is_boolean() && it->get<bool>();
}
} // namespace

bool cloudCampaignPaused(const std::string& campaigns, const std::string& folder) {
    if (campaigns.find("\"paused\"") == std::string::npos) return false; // asked every frame
    const auto j = campaignMap(campaigns);
    const auto it = j.find(folder);
    return it != j.end() && isPaused(*it);
}

std::string withCloudCampaignPaused(const std::string& campaigns, const std::string& folder, bool paused) {
    auto j = campaignMap(campaigns);
    auto& entry = j[folder];
    if (!entry.is_object()) entry = nlohmann::json::object();
    if (paused)
        entry["paused"] = true;
    else
        entry.erase("paused");
    return j.dump();
}

std::vector<std::string> pausedCloudCampaigns(const std::string& campaigns) {
    std::vector<std::string> out;
    if (campaigns.find("\"paused\"") == std::string::npos) return out;
    const auto all = campaignMap(campaigns); // kept for the loop
    for (const auto& [folder, entry] : all.items())
        if (isPaused(entry)) out.push_back(folder);
    return out;
}

std::string cloudCampaignsOf(const std::string& campaigns, const std::vector<std::string>& folders) {
    const auto all = campaignMap(campaigns);
    auto out = nlohmann::json::object();
    for (const auto& f : folders)
        if (const auto it = all.find(f); it != all.end() && it->is_object()) {
            out[f] = *it;
            out[f].erase("paused");
        }
    return out.dump();
}

std::string mergeCloudCampaigns(const std::string& campaigns, const std::string& incoming) {
    auto out = campaignMap(campaigns);
    const auto brought = campaignMap(incoming); // kept for the loop
    for (const auto& [folder, entry] : brought.items()) {
        // The key is part of a web address: nothing but letters and digits.
        const auto plain = [&, &e = entry](const char* name) {
            const auto it = e.find(name);
            if (it == e.end() || !it->is_string()) return false;
            const std::string v = it->get<std::string>();
            return !v.empty() &&
                   v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") ==
                       std::string::npos;
        };
        if (entry.is_object() && plain("key") && plain("code"))
            out[folder] = {{"key", entry["key"]}, {"code", entry["code"]}};
    }
    return out.dump();
}

} // namespace dnd
