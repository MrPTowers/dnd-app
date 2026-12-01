#include "core/log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <system_error>

namespace dnd::log {

namespace {
std::mutex g_mutex;
std::string g_path;
std::string g_marker;
std::size_t g_maxBytes = 1024 * 1024;

const char* levelName(Level level) {
    switch (level) {
    case Level::Debug: return "DEBUG";
    case Level::Info: return "INFO ";
    case Level::Warning: return "WARN ";
    case Level::Error: return "ERROR";
    }
    return "?";
}

std::string timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
    return buffer;
}

void rotateIfNeeded() {
    std::error_code ec;
    if (g_path.empty() || std::filesystem::file_size(g_path, ec) < g_maxBytes || ec) return;
    std::filesystem::rename(g_path, g_path + ".1", ec);
}
} // namespace

void init(const std::string& path, std::size_t maxBytes) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_path = path;
    g_maxBytes = maxBytes;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    rotateIfNeeded();
}

const std::string& path() { return g_path; }

void write(Level level, const std::string& message) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const std::string line = timestamp() + " " + levelName(level) + " " + message;
    if (level >= Level::Warning || g_path.empty()) std::cerr << line << '\n';
    if (g_path.empty()) return;
    rotateIfNeeded();
    std::ofstream out(g_path, std::ios::app);
    if (out) out << line << '\n';
}

bool beginSession(const std::string& markerPath) {
    std::error_code ec;
    const bool crashed = std::filesystem::exists(markerPath, ec);
    g_marker = markerPath;
    std::ofstream(markerPath) << "running\n";
    return crashed;
}

void endSession() {
    if (g_marker.empty()) return;
    std::error_code ec;
    std::filesystem::remove(g_marker, ec);
}

} // namespace dnd::log
