#pragma once

#include <string>

namespace dnd::log {

enum class Level { Debug, Info, Warning, Error };

// Starts logging to `path` (rotated to "<path>.1" when it grows past maxBytes).
// Until init() is called, messages go to stderr only.
void init(const std::string& path, std::size_t maxBytes = 1024 * 1024);
const std::string& path();

void write(Level level, const std::string& message);
inline void debug(const std::string& m) { write(Level::Debug, m); }
inline void info(const std::string& m) { write(Level::Info, m); }
inline void warning(const std::string& m) { write(Level::Warning, m); }
inline void error(const std::string& m) { write(Level::Error, m); }

// Crash marker: created at startup, removed on clean exit. If it still exists at the next
// start, the previous run ended unexpectedly.
bool beginSession(const std::string& markerPath); // returns true if the last session crashed
void endSession();

} // namespace dnd::log
