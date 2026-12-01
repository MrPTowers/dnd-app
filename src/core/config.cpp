#include "core/config.h"

#include <fstream>

#ifndef DND_ASSETS_DIR
#define DND_ASSETS_DIR "assets"
#endif

namespace dnd {

namespace {
std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}
} // namespace

std::string assetPath(const std::string& relative) {
    return std::string(DND_ASSETS_DIR) + "/" + relative;
}

std::string resolveAssetPath(const std::string& path) {
    const bool isAbsolute = (!path.empty() && (path[0] == '/' || path[0] == '\\')) ||
                            (path.size() > 1 && path[1] == ':');
    return isAbsolute ? path : assetPath(path);
}

std::string configPath() { return assetPath("config/app.conf"); }

bool Config::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        values_[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return true;
}

bool Config::save(const std::string& path) const {
    std::ofstream out(path);
    if (!out) return false;
    out << "# DnD App configuration (key=value). Relative paths are resolved against assets/.\n";
    for (const auto& [key, value] : values_) out << key << '=' << value << '\n';
    return true;
}

std::string Config::get(const std::string& key, const std::string& fallback) const {
    const auto it = values_.find(key);
    return it == values_.end() ? fallback : it->second;
}

void Config::set(const std::string& key, const std::string& value) { values_[key] = value; }

} // namespace dnd
