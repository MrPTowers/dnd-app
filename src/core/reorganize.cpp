#include "core/reorganize.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <map>
#include <set>

namespace dnd {

namespace {

bool inFolder(const std::string& path, const std::string& folder) {
    if (folder.empty()) return true;
    return path.size() > folder.size() && path.compare(0, folder.size(), folder) == 0 && path[folder.size()] == '/';
}

std::string firstComponent(const std::string& folder) { return folder.substr(0, folder.find('/')); }

std::vector<std::string> components(const std::string& path) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= path.size()) {
        const auto slash = path.find('/', start);
        out.push_back(path.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return out;
}

bool included(const VaultNote& note, const std::vector<std::string>& folders) {
    for (const auto& f : folders) {
        if (f.empty() ? note.folder.empty() : (note.folder == f || inFolder(note.folder, f))) return true;
    }
    return false;
}

// Tags that describe a note's kind; cross-cutting tags (HUB, utility) have no home folder
// and are skipped naturally.
std::string sessionTag(const VaultNote& note) {
    for (const auto& t : note.tags)
        if (equalsIgnoreCase(t, "dnd/session") || equalsIgnoreCase(t, "session")) return t;
    return "";
}

std::string wikilinkTargetText(const std::string& text) {
    const auto links = parseWikiLinks(text);
    return links.empty() ? trim(text) : links.front().target;
}

bool namesMatch(const std::string& a, const std::string& b) {
    if (equalsIgnoreCase(a, b)) return true;
    const std::size_t shorter = std::min(a.size(), b.size());
    return shorter >= 6 && editDistance(toLower(a), toLower(b)) <= (shorter >= 10 ? 2 : 1);
}

} // namespace

int editDistance(const std::string& a, const std::string& b) {
    std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) prev[j] = static_cast<int>(j);
    for (std::size_t i = 1; i <= a.size(); ++i) {
        cur[0] = static_cast<int>(i);
        for (std::size_t j = 1; j <= b.size(); ++j)
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
        std::swap(prev, cur);
    }
    return prev[b.size()];
}

bool isProtectedFolder(const std::string& folder) {
    for (const auto& part : components(folder)) {
        const std::string p = toLower(part);
        if (p == "templates" || p == ".obsidian" || p == "assets" || p == "attachments" || p == "dnd toolbox" ||
            p == ".trash")
            return true;
    }
    return false;
}

std::string detectWorldFolder(const VaultIndex& vault) {
    std::map<std::string, int> counts;
    for (const auto& n : vault.notes())
        if (!n.tags.empty() && n.folder.find('/') != std::string::npos && !isProtectedFolder(n.folder))
            ++counts[firstComponent(n.folder)];
    std::string best;
    int bestCount = 0;
    for (const auto& [folder, count] : counts)
        if (count > bestCount) {
            best = folder;
            bestCount = count;
        }
    return best;
}

std::string homeFolderFor(const VaultIndex& vault, const std::string& tag, const std::string& world,
                          const std::vector<std::string>& ignoredFolders) {
    // Learn from notes outside protected folders: the deepest folder holding at least 75%
    // of the tag's notes (a tag spread across the vault has no home).
    std::map<std::string, int> counts;
    int total = 0;
    for (const VaultNote* n : vault.withTag(tag)) {
        if (isProtectedFolder(n->folder) || included(*n, ignoredFolders)) continue;
        ++total;
        std::string prefix;
        for (const auto& part : components(n->folder)) {
            if (part.empty()) break;
            prefix += (prefix.empty() ? "" : "/") + part;
            ++counts[prefix];
        }
    }
    std::string learned;
    if (total >= 2)
        for (const auto& [folder, count] : counts)
            if (count * 4 >= total * 3 &&
                std::count(folder.begin(), folder.end(), '/') >= std::count(learned.begin(), learned.end(), '/') &&
                (learned.empty() || folder.size() > learned.size()))
                learned = folder;
    // The world folder itself (e.g. "Sagar") is too broad to be a home.
    if (!learned.empty() && learned.find('/') != std::string::npos) return learned;
    const std::string base = world.empty() ? "" : world + "/";
    const std::string t = toLower(tag);
    if (t == "shop" || t == "shops") return base + "World Lore/Shops";
    if (t == "item" || t == "items" || t == "magic-item") return base + "World Lore/Items";
    if (t == "monster" || t == "creature" || t == "dnd-toolbox/monster") return base + "World Lore/Creatures";
    return "";
}

std::string regionFor(const VaultIndex& vault, const VaultNote& note, const std::string& home) {
    // Region subfolders: immediate children of `home`.
    std::vector<std::string> regions;
    for (const auto& f : vault.folders())
        if (inFolder(f, home) && f.find('/', home.size() + 1) == std::string::npos)
            regions.push_back(f.substr(home.size() + 1));
    if (regions.empty()) return "";

    // Candidate names: location/region properties first (weighted), then linked notes'
    // titles and folders.
    std::map<std::string, int> score;
    auto vote = [&](const std::string& name, int weight) {
        for (const auto& r : regions)
            if (namesMatch(r, name)) score[r] += weight;
    };
    auto voteNote = [&](const VaultNote* target, int weight) {
        if (!target) return;
        vote(target->title, weight);
        for (const auto& part : components(target->folder)) vote(part, weight);
    };
    if (const auto text = vault.text(note.path)) {
        const Note parsed = Note::parse(*text);
        for (const char* key : {"location", "region", "nation", "place", "home"}) {
            std::vector<std::string> values = parsed.getList(key);
            if (values.empty() && parsed.has(key)) values.push_back(parsed.get(key, ""));
            for (const auto& v : values) {
                for (const auto& link : parseWikiLinks(v)) {
                    vote(link.target, 5);
                    voteNote(vault.resolve(link.target, note.path), 5);
                }
                if (v.find("[[") == std::string::npos) vote(trim(v), 5);
            }
        }
    }
    for (const auto& link : note.links) {
        if (link.embed) continue;
        voteNote(vault.resolve(link.target, note.path), 1);
    }
    std::string best;
    int bestScore = 0;
    for (const auto& [region, s] : score)
        if (s > bestScore) {
            best = region;
            bestScore = s;
        }
    return best;
}

std::vector<PlannedMove> planReorganization(const VaultIndex& vault, const ReorgOptions& options) {
    std::vector<PlannedMove> moves;
    const std::string world = detectWorldFolder(vault);
    std::map<std::string, std::string> homes; // tag -> home folder (cached)
    auto homeOf = [&](const std::string& tag) -> const std::string& {
        auto it = homes.find(tag);
        if (it == homes.end()) it = homes.emplace(tag, homeFolderFor(vault, tag, world, options.includedFolders)).first;
        return it->second;
    };
    std::set<std::string> taken; // target paths already planned
    for (const auto& n : vault.notes()) taken.insert(toLower(n.path));

    for (const auto& note : vault.notes()) {
        if (isProtectedFolder(note.folder) || !included(note, options.includedFolders)) continue;
        PlannedMove move;
        move.from = note.path;
        std::string targetFolder;

        const bool isPc = std::any_of(note.tags.begin(), note.tags.end(),
                                      [](const std::string& t) { return equalsIgnoreCase(t, "pc"); });
        if (isPc) {
            // PCs belong to a campaign: its "campaign" property names one of the known campaigns.
            move.kind = "pc";
            std::string campaign;
            if (const auto text = vault.text(note.path))
                campaign = wikilinkTargetText(Note::parse(*text).get("campaign", ""));
            for (const auto& [group, folder] : options.sessionGroups) {
                if (!campaign.empty() && (equalsIgnoreCase(folder.substr(folder.rfind('/') + 1), campaign) ||
                                          equalsIgnoreCase(group, campaign)))
                    targetFolder = folder + "/PCs";
                if (inFolder(note.folder, folder)) targetFolder = note.folder; // already in its campaign
            }
            if (targetFolder.empty()) {
                move.unsure = true;
                move.reason = "PC without a known campaign";
            } else {
                move.reason = "PC of " + targetFolder.substr(0, targetFolder.rfind('/'));
            }
        } else if (const std::string tag = sessionTag(note); !tag.empty()) {
            move.kind = "session";
            std::string group;
            if (const auto text = vault.text(note.path)) {
                const Note parsed = Note::parse(*text);
                group = parsed.get("session-group", parsed.get("group", ""));
            }
            const auto it = options.sessionGroups.find(group);
            if (it != options.sessionGroups.end()) {
                targetFolder = it->second + "/Sessions";
                move.reason = "session note of group " + group;
            } else {
                move.unsure = true;
                move.reason = group.empty() ? "session note without a group" : "unknown session group " + group;
            }
        } else {
            // The tag with the most specific home folder decides.
            std::string bestTag, bestHome;
            for (const auto& tag : note.tags) {
                const std::string& home = homeOf(tag);
                if (home.empty()) continue;
                if (bestHome.empty() ||
                    std::count(home.begin(), home.end(), '/') > std::count(bestHome.begin(), bestHome.end(), '/')) {
                    bestTag = tag;
                    bestHome = home;
                }
            }
            if (bestHome.empty()) {
                move.unsure = true;
                move.kind = note.tags.empty() ? "untagged" : note.tags.front();
                move.reason = note.tags.empty() ? "no tags" : "no folder known for #" + note.tags.front();
            } else {
                move.kind = bestTag;
                if (note.folder == bestHome || inFolder(note.folder, bestHome)) continue; // already home
                targetFolder = bestHome;
                const std::string region = regionFor(vault, note, bestHome);
                // Do notes with this tag live directly in the home folder, or only in its subfolders?
                const auto tagged = vault.withTag(bestTag);
                const bool direct = std::any_of(tagged.begin(), tagged.end(), [&](const VaultNote* n) {
                    return n->folder == bestHome && !included(*n, options.includedFolders);
                });
                if (!region.empty()) {
                    targetFolder += "/" + region;
                    move.reason = "#" + bestTag;
                    move.reason += ", region ";
                    move.reason += region;
                } else if (direct) {
                    move.reason = "#" + bestTag + " notes live here";
                } else {
                    move.unsure = true;
                    move.reason = "#" + bestTag;
                    move.reason += " notes are split between subfolders of ";
                    move.reason += bestHome;
                }
            }
        }
        if (!move.unsure) {
            if (targetFolder == note.folder) continue;
            move.to = targetFolder + "/" + note.title + ".md";
            if (taken.count(toLower(move.to))) {
                move.unsure = true;
                move.reason = "a note with this name already exists in " + targetFolder;
                move.to.clear();
            } else {
                taken.insert(toLower(move.to));
            }
        }
        moves.push_back(std::move(move));
    }
    std::sort(moves.begin(), moves.end(), [](const PlannedMove& a, const PlannedMove& b) {
        if (a.unsure != b.unsure) return !a.unsure;
        return a.from < b.from;
    });
    return moves;
}

} // namespace dnd
