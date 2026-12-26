#include "core/worlds.h"

#include "core/calendar.h"
#include "core/reorganize.h" // isProtectedFolder
#include "core/text.h"
#include "core/vault.h"

#include <algorithm>

namespace dnd {

namespace {
bool under(const std::string& path, const std::string& folder) {
    return path.size() >= folder.size() && path.compare(0, folder.size(), folder) == 0 &&
           (path.size() == folder.size() || path[folder.size()] == '/');
}
std::string lastOf(const std::string& folder) {
    const auto slash = folder.rfind('/');
    return slash == std::string::npos ? folder : folder.substr(slash + 1);
}
std::string parentOf(const std::string& folder) {
    const auto slash = folder.rfind('/');
    return slash == std::string::npos ? "" : folder.substr(0, slash);
}
} // namespace

std::vector<std::string> worldsOf(const std::vector<std::string>& campaignsFolders) {
    std::vector<std::string> all;
    all.reserve(campaignsFolders.size());
    for (const auto& f : campaignsFolders) all.push_back(parentOf(f));
    std::sort(all.begin(), all.end());
    std::vector<std::string> out;
    for (const auto& w : all) {
        const bool known = std::any_of(out.begin(), out.end(), [&w](const std::string& o) {
            return o == w || (!o.empty() && under(w, o)); // sorted: the outer one comes first
        });
        if (!known) out.push_back(w);
    }
    return out;
}

bool WorldScope::inside(const std::string& path) const {
    if (!world.empty()) return under(path, world);
    return std::none_of(worlds.begin(), worlds.end(),
                        [&path](const std::string& w) { return !w.empty() && under(path, w); });
}

bool WorldScope::has(const std::string& path) const {
    return std::none_of(worlds.begin(), worlds.end(),
                        [&](const std::string& w) { return !w.empty() && w != world && under(path, w); });
}

const VaultNote* worldCalendarNote(const VaultIndex& vault, const WorldScope& scope) {
    const auto first = [&](const auto& wanted) -> const VaultNote* {
        for (const auto& n : vault.notes()) {
            if (!containsIgnoreCase(n.title, "calendar") || isProtectedFolder(n.folder) || !wanted(n)) continue;
            if (const auto text = vault.text(n.path); text && parseCalendarNote(*text).valid()) return &n;
        }
        return nullptr;
    };
    if (scope.several())
        if (const VaultNote* own = first([&](const VaultNote& n) { return scope.inside(n.path); })) return own;
    return first([&](const VaultNote& n) { return scope.has(n.path); });
}

const VaultNote* worldTimelineNote(const VaultIndex& vault, const WorldScope& scope, const std::string& calendarPath) {
    const std::string beside = parentOf(calendarPath);
    const std::string named = toLower(lastOf(scope.world)) + " timeline";
    const VaultNote *own = nullptr, *shared = nullptr;
    for (const auto& n : vault.notes()) {
        const std::string title = toLower(trim(n.title));
        if ((title != "timeline" && title != named) || isProtectedFolder(n.folder) || !scope.has(n.path)) continue;
        const bool mine = scope.several() && scope.inside(n.path);
        if (n.folder == beside && (mine || !scope.several())) return &n;
        if (mine && !own) own = &n;
        if (!shared) shared = &n;
    }
    return own ? own : shared;
}

const VaultNote* worldNoteCalled(const VaultIndex& vault, const WorldScope& scope, const std::string& title) {
    if (scope.several())
        for (const auto& n : vault.notes())
            if (equalsIgnoreCase(n.title, title) && scope.inside(n.path) && !isProtectedFolder(n.folder)) return &n;
    return vault.resolve(title);
}

} // namespace dnd
