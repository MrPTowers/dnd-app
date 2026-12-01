#include "core/config.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#endif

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

namespace {
std::string executableDir() {
#if defined(_WIN32)
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0) return "";
    return std::filesystem::path(std::wstring(buffer, length)).parent_path().u8string();
#else
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::string() : exe.parent_path().string();
#endif
}

// assets/ directory: $DND_APP_ASSETS, else assets/ next to the executable (installed or
// Windows builds), else the source tree the app was built from (development).
const std::string& assetsDir() {
    static const std::string dir = [] {
        if (const char* env = std::getenv("DND_APP_ASSETS"); env && *env) return std::string(env);
        std::error_code ec;
        const std::string exeDir = executableDir();
        if (!exeDir.empty() && std::filesystem::exists(std::filesystem::path(exeDir) / "assets" / "fonts", ec))
            return exeDir + "/assets";
        // Installed on Linux (also inside the AppImage): <prefix>/bin/DND-App + <prefix>/share/dnd-app/assets
        const auto shared = std::filesystem::path(exeDir) / ".." / "share" / "dnd-app" / "assets";
        if (!exeDir.empty() && std::filesystem::exists(shared / "fonts", ec))
            return std::filesystem::weakly_canonical(shared, ec).string();
        return std::string(DND_ASSETS_DIR);
    }();
    return dir;
}
} // namespace

std::string assetPath(const std::string& relative) { return assetsDir() + "/" + relative; }

std::string resolveAssetPath(const std::string& path) {
    const bool isAbsolute =
        (!path.empty() && (path[0] == '/' || path[0] == '\\')) || (path.size() > 1 && path[1] == ':');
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
