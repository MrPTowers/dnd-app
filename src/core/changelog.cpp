#include "core/changelog.h"

#include "core/text.h"

#include <cctype>
#include <sstream>

namespace dnd {

std::vector<ChangelogEntry> parseChangelog(const std::string& markdown) {
    std::vector<ChangelogEntry> out;
    std::istringstream in(markdown);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("## ", 0) == 0) {
            const std::string heading = trim(line.substr(3));
            if (!heading.empty() && std::isdigit(static_cast<unsigned char>(heading[0]))) {
                ChangelogEntry e;
                const auto dash = heading.find(" - ");
                e.version = trim(heading.substr(0, dash));
                if (dash != std::string::npos) e.date = trim(heading.substr(dash + 3));
                out.push_back(std::move(e));
                continue;
            }
        }
        if (!out.empty()) out.back().body += line + "\n";
    }
    for (auto& e : out) e.body = trim(e.body);
    return out;
}

int compareVersions(const std::string& fullA, const std::string& fullB) {
    // "1.0.0-rc.2": the numbers first; then a release candidate comes before its release, rc.1 before rc.2 (#460).
    const auto dash = [](const std::string& v) { return v.find('-'); };
    const std::string a = fullA.substr(0, dash(fullA)), b = fullB.substr(0, dash(fullB));
    std::istringstream sa(a), sb(b);
    std::string pa, pb;
    for (int i = 0; i < 4; ++i) {
        if (!std::getline(sa, pa, '.')) pa = "0";
        if (!std::getline(sb, pb, '.')) pb = "0";
        const long na = std::strtol(pa.c_str(), nullptr, 10);
        const long nb = std::strtol(pb.c_str(), nullptr, 10);
        if (na != nb) return na < nb ? -1 : 1;
    }
    const bool preA = dash(fullA) != std::string::npos, preB = dash(fullB) != std::string::npos;
    if (preA != preB) return preA ? -1 : 1;
    if (!preA) return 0;
    const auto number = [](const std::string& v) {
        const auto dot = v.find_last_of('.');
        return dot == std::string::npos ? 0L : std::strtol(v.c_str() + dot + 1, nullptr, 10);
    };
    const long ra = number(fullA.substr(dash(fullA))), rb = number(fullB.substr(dash(fullB)));
    return ra == rb ? 0 : ra < rb ? -1 : 1;
}

std::vector<ChangelogEntry> changesSince(const std::vector<ChangelogEntry>& entries, const std::string& lastSeen,
                                         const std::string& current) {
    std::vector<ChangelogEntry> out;
    for (const auto& e : entries)
        if ((lastSeen.empty() || compareVersions(e.version, lastSeen) > 0) && compareVersions(e.version, current) <= 0)
            out.push_back(e);
    return out;
}

} // namespace dnd
