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

} // namespace dnd
