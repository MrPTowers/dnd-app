#include "core/world_settings.h"

#include "core/text.h"

#include <nlohmann/json.hpp>

#include <sstream>

namespace dnd {

using nlohmann::json;

std::string worldSettingsPath(const std::string& world) {
    return (world.empty() ? "" : world + "/") + "DnD Toolbox/World.json";
}

std::string cleanWorldFolder(const std::string& folder) {
    std::string out;
    std::istringstream parts(folder);
    for (std::string part; std::getline(parts, part, '/');) {
        part = trim(part);
        if (part.empty()) continue;
        if (part.front() == '.' || part.find_first_of("\\:*?\"<>|") != std::string::npos) return "";
        out += (out.empty() ? "" : "/") + part;
    }
    return out;
}

WorldSettings parseWorldSettings(const std::string& text) {
    WorldSettings s;
    json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return s;
    if (const auto it = j.find("noteIds"); it != j.end() && it->is_boolean()) s.noteIds = it->get<bool>();
    if (const auto it = j.find("folders"); it != j.end() && it->is_object())
        for (const auto& [type, folder] : it->items()) {
            if (!folder.is_string()) continue;
            const std::string set = folder.get<std::string>();
            if (const std::string rule = set == "*" ? set : cleanWorldFolder(set); !rule.empty())
                s.folders[type] = rule;
        }
    j.erase("noteIds");
    j.erase("folders");
    if (!j.empty()) s.other = j.dump();
    return s;
}

std::string serializeWorldSettings(const WorldSettings& s) {
    json j = json::parse(s.other, nullptr, false);
    if (!j.is_object()) j = json::object();
    j["noteIds"] = s.noteIds;
    if (!s.folders.empty()) j["folders"] = s.folders;
    return j.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

} // namespace dnd
