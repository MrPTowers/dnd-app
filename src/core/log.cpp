#include "core/log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <system_error>
#include <thread>

namespace dnd::log {

namespace {
std::mutex g_mutex;
std::string g_path;
std::ofstream g_stream;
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
    for (int attempt = 0; attempt < 5; ++attempt) { // the file may be briefly locked
        std::filesystem::remove(g_path + ".1", ec);
        std::filesystem::rename(g_path, g_path + ".1", ec);
        if (!ec) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}
} // namespace

void init(const std::string& path, std::size_t maxBytes) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_stream.is_open()) g_stream.close();
    g_path = path;
    g_maxBytes = maxBytes;
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    rotateIfNeeded();
    g_stream.open(path, std::ios::app);
}

const std::string& path() { return g_path; }

void write(Level level, const std::string& message) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const std::string line = timestamp() + " " + levelName(level) + " " + message;
    if (level >= Level::Warning || g_path.empty()) std::cerr << line << '\n';
    if (g_stream) {
        g_stream << line << '\n';
        g_stream.flush(); // so the log survives a crash
    }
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
