#include "core/recents.h"

#include <algorithm>

namespace dnd {

std::vector<std::string> keyList(const std::string& line) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < line.size();) {
        const std::size_t end = std::min(line.find('|', at), line.size());
        std::string key = line.substr(at, end - at);
        if (!key.empty() && std::find(out.begin(), out.end(), key) == out.end()) out.push_back(std::move(key));
        at = end + 1;
    }
    return out;
}

std::string keyLine(const std::vector<std::string>& keys) {
    std::string out;
    for (const std::string& key : keys) out += (out.empty() ? "" : "|") + key;
    return out;
}

bool useKey(std::string& line, const std::string& key, std::size_t shown, std::size_t most) {
    auto keys = keyList(line);
    const auto at = std::find(keys.begin(), keys.end(), key);
    if (at != keys.end() && static_cast<std::size_t>(at - keys.begin()) < shown) return false;
    if (at != keys.end()) keys.erase(at);
    keys.insert(keys.begin(), key);
    if (keys.size() > most) keys.resize(most);
    line = keyLine(keys);
    return true;
}

bool hasKey(const std::string& line, const std::string& key) {
    const auto keys = keyList(line);
    return std::find(keys.begin(), keys.end(), key) != keys.end();
}

void toggleKey(std::string& line, const std::string& key) {
    auto keys = keyList(line);
    if (const auto at = std::find(keys.begin(), keys.end(), key); at != keys.end())
        keys.erase(at);
    else
        keys.push_back(key);
    line = keyLine(keys);
}

} // namespace dnd
