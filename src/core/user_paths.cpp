#include "core/user_paths.h"

#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace dnd {

namespace {
const char* nonEmpty(const char* s) { return s && *s ? s : nullptr; }
} // namespace

std::string userConfigDirFor(const EnvLookup& env) {
    if (const char* overrideDir = nonEmpty(env("DND_APP_CONFIG_DIR"))) return overrideDir;
#if defined(_WIN32)
    if (const char* appData = nonEmpty(env("APPDATA"))) return std::string(appData) + "\\dnd-app";
#elif defined(__APPLE__)
    if (const char* home = nonEmpty(env("HOME"))) return std::string(home) + "/Library/Application Support/dnd-app";
#else
    if (const char* xdg = nonEmpty(env("XDG_CONFIG_HOME"))) return std::string(xdg) + "/dnd-app";
    if (const char* home = nonEmpty(env("HOME"))) return std::string(home) + "/.config/dnd-app";
#endif
    return "dnd-app-config";
}

std::string userConfigDir() {
    static const std::string dir = [] {
        std::string d = userConfigDirFor([](const char* name) { return std::getenv(name); });
        std::error_code ec;
        std::filesystem::create_directories(d, ec);
        return d;
    }();
    return dir;
}

std::string userFile(const std::string& name) { return userConfigDir() + "/" + name; }

} // namespace dnd
