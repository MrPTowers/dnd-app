#pragma once

// CHANGELOG.md parsing for Settings > About and the "What's new" notice after an update.

#include <string>
#include <vector>

namespace dnd {

struct ChangelogEntry {
    std::string version; // "0.11.1"
    std::string date;    // "2026-12-01" ("" if missing)
    std::string body;    // markdown under the heading
};

// "## 0.11.1 - 2026-12-01" headings, newest first as written in the file.
std::vector<ChangelogEntry> parseChangelog(const std::string& markdown);

// -1, 0 or 1 comparing dotted versions numerically ("0.10.0" > "0.9.3"); missing parts count as 0. A release
// candidate comes before its release: 1.0.0-rc.1 < 1.0.0-rc.2 < 1.0.0.
int compareVersions(const std::string& a, const std::string& b);

// The entries newer than `lastSeen` and not newer than `current` (all up to `current` when
// lastSeen is empty).
std::vector<ChangelogEntry> changesSince(const std::vector<ChangelogEntry>& entries, const std::string& lastSeen,
                                         const std::string& current);

} // namespace dnd
