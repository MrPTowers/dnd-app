#include "core/reorganize.h"

#include "core/note.h"
#include "core/storage.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <string_view>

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
    auto count = [&](bool skipIgnored) {
        counts.clear();
        total = 0;
        for (const VaultNote* n : vault.withTag(tag)) {
            // Root notes (DM tools) and notes being tidied don't define where a tag lives.
            if (n->folder.empty() || isProtectedFolder(n->folder) || (skipIgnored && included(*n, ignoredFolders)))
                continue;
            ++total;
            std::string prefix;
            for (const auto& part : components(n->folder)) {
                if (part.empty()) break;
                prefix += (prefix.empty() ? "" : "/") + part;
                ++counts[prefix];
            }
        }
    };
    count(true);
    // Everything with this tag is being tidied (e.g. the whole world folder is ticked): learn
    // from all of it, so notes already in a good place are recognised as such.
    if (total < 2) count(false);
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

std::string campaignFolderOf(const std::string& path, const std::vector<std::string>& campaignFolders) {
    for (const auto& c : campaignFolders)
        if (!c.empty() && inFolder(path, c)) return c;
    return "";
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

    std::vector<std::string> campaigns = options.campaignFolders;
    for (const auto& [group, folder] : options.sessionGroups)
        if (std::find(campaigns.begin(), campaigns.end(), folder) == campaigns.end()) campaigns.push_back(folder);

    for (const auto& note : vault.notes()) {
        // Root notes are DM tools: never moved.
        if (note.folder.empty() || isProtectedFolder(note.folder) || !included(note, options.includedFolders)) continue;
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
                    return n->folder == bestHome; // notes already there count, ticked or not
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
            // Shared notes (anything outside a campaign) never move into a campaign, except
            // that campaign's own sessions and PCs.
            const std::string fromCampaign = campaignFolderOf(note.path, campaigns);
            const std::string toCampaign = campaignFolderOf(targetFolder + "/x.md", campaigns);
            if (!toCampaign.empty() && fromCampaign != toCampaign && move.kind != "session" && move.kind != "pc") {
                move.unsure = true;
                move.reason = "shared note: won't move into " + toCampaign.substr(toCampaign.rfind('/') + 1);
            }
        }
        if (!move.unsure) {
            move.to = targetFolder + "/" + note.title + ".md";
            if (taken.count(toLower(move.to))) {
                move.unsure = true;
                move.reason = "a note with this name already exists in " + targetFolder;
                move.to.clear();
            } else {
                taken.insert(toLower(move.to));
            }
        }
        // A note in the world (or one of its campaigns) that nobody can place stays where it is;
        // "needs a folder" is for notes outside the world, like an unsorted folder.
        const bool inWorld =
            (!world.empty() && inFolder(note.path, world)) || !campaignFolderOf(note.path, campaigns).empty();
        if (move.unsure && move.to.empty() && inWorld && move.reason.find("already exists") == std::string::npos &&
            move.reason.find("shared note") == std::string::npos)
            continue;
        if (!move.to.empty()) {
            const std::string c = campaignFolderOf(move.to, campaigns);
            move.scope = !c.empty()                                   ? c.substr(c.rfind('/') + 1)
                         : !world.empty() && inFolder(move.to, world) ? "world"
                                                                      : "";
        }
        moves.push_back(std::move(move));
    }
    std::sort(moves.begin(), moves.end(), [](const PlannedMove& a, const PlannedMove& b) {
        if (a.unsure != b.unsure) return !a.unsure;
        return a.from < b.from;
    });
    return moves;
}

// ---- Applying a plan ---------------------------------------------------------------------------

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

std::string concat(std::initializer_list<std::string_view> parts) {
    std::string out;
    for (const auto& p : parts) out.append(p);
    return out;
}

std::string folderPart(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

// "a/b/../c/./d" -> "a/c/d"
std::string normalizePath(const std::string& path) {
    std::vector<std::string> out;
    for (const auto& part : components(path)) {
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            if (!out.empty()) out.pop_back();
            continue;
        }
        out.push_back(part);
    }
    std::string joined;
    for (const auto& part : out) joined += (joined.empty() ? "" : "/") + part;
    return joined;
}

// Relative path from folder `from` to vault path `to`.
std::string relativePath(const std::string& from, const std::string& to) {
    const auto a = from.empty() ? std::vector<std::string>{} : components(from);
    const auto b = components(to);
    std::size_t common = 0;
    while (common < a.size() && common + 1 < b.size() && a[common] == b[common]) ++common;
    std::string rel;
    for (std::size_t i = common; i < a.size(); ++i) rel += "../";
    for (std::size_t i = common; i < b.size(); ++i) rel += b[i] + (i + 1 < b.size() ? "/" : "");
    return rel;
}

std::string urlDecode(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const int v = std::stoi(s.substr(i + 1, 2), nullptr, 16);
            out += static_cast<char>(v);
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string urlEncodeSpaces(const std::string& s) {
    std::string out;
    for (char c : s) out += c == ' ' ? std::string("%20") : std::string(1, c);
    return out;
}

const std::string* lookupMoved(const std::map<std::string, std::string>& moved, const std::string& path) {
    for (const auto& [from, to] : moved)
        if (equalsIgnoreCase(from, path)) return &to;
    return nullptr;
}

bool hasExtension(const std::string& name) {
    const auto dot = name.rfind('.');
    return dot != std::string::npos && name.find('/', dot) == std::string::npos && dot + 1 < name.size();
}

std::string stripMd(const std::string& path) {
    return path.size() > 3 && toLower(path.substr(path.size() - 3)) == ".md" ? path.substr(0, path.size() - 3) : path;
}

std::string timestamp() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d_%H%M%S", &local);
    return buffer;
}

json stampJson(const FileStamp& st) { return {{"size", st.size}, {"modified", st.modified}}; }

bool sameStamp(const json& j, const FileStamp& st) {
    return st.exists && j.value("size", std::uintmax_t{0}) == st.size &&
           j.value("modified", decltype(st.modified){}) == st.modified;
}

bool moveFile(const fs::path& from, const fs::path& to, std::string& error) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::rename(from, to, ec);
    if (ec) { // e.g. across devices: copy then remove
        ec.clear();
        fs::copy_file(from, to, fs::copy_options::none, ec);
        if (!ec) fs::remove(from, ec);
    }
    if (ec) error = ec.message();
    return !ec;
}

} // namespace

std::string rewriteLinks(const std::string& text, const std::string& oldNotePath, const std::string& newNotePath,
                         const std::map<std::string, std::string>& moved, int* changes) {
    const std::string oldFolder = folderPart(oldNotePath), newFolder = folderPart(newNotePath);
    const bool noteMoved = oldNotePath != newNotePath;
    std::string out;
    out.reserve(text.size());
    int count = 0;
    bool fence = false;
    std::size_t lineStart = 0;
    while (lineStart < text.size()) {
        const auto nl = text.find('\n', lineStart);
        std::string line = text.substr(lineStart, nl == std::string::npos ? std::string::npos : nl - lineStart + 1);
        lineStart = nl == std::string::npos ? text.size() : nl + 1;
        if (trim(line).rfind("```", 0) == 0) fence = !fence;
        if (fence || trim(line).rfind("```", 0) == 0) {
            out += line;
            continue;
        }
        std::string result;
        std::size_t i = 0;
        while (i < line.size()) {
            // [[target#heading|alias]] with a path-style target
            if (line.compare(i, 2, "[[") == 0) {
                const auto close = line.find("]]", i + 2);
                if (close != std::string::npos) {
                    const std::string inner = line.substr(i + 2, close - i - 2);
                    const auto cut = inner.find_first_of("#|");
                    const std::string target = inner.substr(0, cut);
                    const std::string rest = cut == std::string::npos ? "" : inner.substr(cut);
                    if (target.find('/') != std::string::npos) {
                        const std::string path = hasExtension(target) ? target : target + ".md";
                        if (const std::string* to = lookupMoved(moved, normalizePath(path))) {
                            const std::string replaced = hasExtension(target) ? *to : stripMd(*to);
                            result += concat({"[[", replaced, rest, "]]"});
                            ++count;
                            i = close + 2;
                            continue;
                        }
                    }
                    result += line.substr(i, close + 2 - i);
                    i = close + 2;
                    continue;
                }
            }
            // [text](url) markdown links to local files
            if (line[i] == ']' && i + 1 < line.size() && line[i + 1] == '(') {
                const auto close = line.find(')', i + 2);
                if (close != std::string::npos) {
                    const std::string url = line.substr(i + 2, close - i - 2);
                    const bool external = url.find("://") != std::string::npos || url.rfind("mailto:", 0) == 0 ||
                                          url.empty() || url[0] == '#';
                    if (!external) {
                        const auto hashPos = url.find('#');
                        const std::string anchor = hashPos == std::string::npos ? "" : url.substr(hashPos);
                        const std::string raw = url.substr(0, hashPos);
                        const bool encoded = raw.find("%20") != std::string::npos;
                        const std::string decoded = urlDecode(raw);
                        const bool absolute = !decoded.empty() && decoded[0] == '/';
                        const std::string resolved =
                            normalizePath(absolute ? decoded.substr(1)
                                                   : (oldFolder.empty() ? decoded : concat({oldFolder, "/", decoded})));
                        const std::string* to = lookupMoved(moved, resolved);
                        if (to || (noteMoved && !absolute)) {
                            const std::string target = to ? *to : resolved;
                            std::string fresh = absolute ? "/" + target : relativePath(newFolder, target);
                            if (encoded) fresh = urlEncodeSpaces(fresh);
                            if (fresh + anchor != url) {
                                result += concat({"](", fresh, anchor, ")"});
                                ++count;
                                i = close + 1;
                                continue;
                            }
                        }
                    }
                }
            }
            result += line[i++];
        }
        out += result;
    }
    if (changes) *changes = count;
    return out;
}

bool isObsidianRunning() {
#if defined(_WIN32)
    FILE* pipe = _popen("tasklist /FI \"IMAGENAME eq Obsidian.exe\" /NH 2>NUL", "r");
#else
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator("/proc", ec)) {
        const auto comm = readFile((entry.path() / "comm").string());
        if (comm && toLower(trim(*comm)) == "obsidian") return true;
    }
    // WSL: Obsidian runs on the Windows side.
    const auto version = readFile("/proc/version");
    const bool wsl = version && containsIgnoreCase(*version, "microsoft");
#if defined(__APPLE__)
    FILE* pipe = popen("pgrep -x Obsidian 2>/dev/null", "r");
#else
    FILE* pipe = wsl ? popen("tasklist.exe /FI \"IMAGENAME eq Obsidian.exe\" /NH 2>/dev/null", "r") : nullptr;
#endif
#endif
    if (!pipe) return false;
    std::string output;
    char buffer[256];
    while (std::fgets(buffer, sizeof(buffer), pipe)) output += buffer;
#if defined(_WIN32)
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return containsIgnoreCase(output, "obsidian");
}

ReorgResult applyReorganization(const VaultIndex& vault, const std::vector<PlannedMove>& moves,
                                const std::string& backupRoot) {
    ReorgResult result;
    const fs::path root = fs::u8path(vault.root());
    std::map<std::string, std::string> moved; // notes and attachments: old -> new
    for (const auto& m : moves)
        if (!m.to.empty() && m.to != m.from && !fs::exists(root / fs::u8path(m.to))) moved[m.from] = m.to;
    if (moved.empty()) return result;

    // Attachments next to a moved note, used only by moved notes, move along.
    std::map<std::string, std::vector<std::string>> users; // attachment -> notes embedding it
    for (const auto& n : vault.notes())
        for (const auto& link : n.links)
            if (link.embed)
                if (const std::string a = vault.resolveAttachment(link.target, n.path); !a.empty())
                    users[a].push_back(n.path);
    std::map<std::string, std::string> attachments;
    for (const auto& [from, to] : moved) {
        const std::string oldFolder = folderPart(from), newFolder = folderPart(to);
        for (const auto& [attachment, notes] : users) {
            const std::string aFolder = folderPart(attachment);
            const bool beside =
                aFolder == oldFolder || aFolder == (oldFolder.empty() ? "" : oldFolder + "/") + "attachments";
            if (!beside || isProtectedFolder(aFolder) || attachments.count(attachment)) continue;
            if (std::find(notes.begin(), notes.end(), from) == notes.end()) continue;
            if (!std::all_of(notes.begin(), notes.end(), [&](const std::string& p) { return moved.count(p) > 0; }))
                continue;
            const std::string suffix = attachment.substr(oldFolder.empty() ? 0 : oldFolder.size() + 1);
            const std::string target = newFolder.empty() ? suffix : concat({newFolder, "/", suffix});
            if (!fs::exists(root / fs::u8path(target))) attachments[attachment] = target;
        }
    }
    for (const auto& [a, t] : attachments) moved[a] = t;

    // New text for every note whose links change.
    std::map<std::string, std::string> newTexts; // final path -> text
    for (const auto& n : vault.notes()) {
        const auto text = vault.text(n.path);
        if (!text) continue;
        const auto it = moved.find(n.path);
        const std::string finalPath = it == moved.end() ? n.path : it->second;
        int changes = 0;
        std::string updated = rewriteLinks(*text, n.path, finalPath, moved, &changes);
        if (changes > 0) {
            newTexts[finalPath] = std::move(updated);
            result.linksRewritten += changes;
        }
    }

    // Backup of everything that moves or changes, before touching the vault.
    const fs::path logDir = fs::u8path(backupRoot) / timestamp();
    std::error_code ec;
    fs::create_directories(logDir / "files", ec);
    std::set<std::string> originals;
    for (const auto& [from, to] : moved) originals.insert(from);
    for (const auto& [finalPath, text] : newTexts) {
        std::string original = finalPath;
        for (const auto& [from, to] : moved)
            if (to == finalPath) original = from;
        originals.insert(original);
    }
    for (const auto& path : originals) {
        const fs::path dest = logDir / "files" / fs::u8path(path);
        fs::create_directories(dest.parent_path(), ec);
        fs::copy_file(root / fs::u8path(path), dest, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            result.errors.push_back("Backup failed for " + path + ": " + ec.message() + " - nothing was moved.");
            return result;
        }
    }

    // Folders that don't exist yet (removed again on undo if left empty).
    std::set<std::string> created;
    for (const auto& [from, to] : moved)
        for (std::string f = folderPart(to); !f.empty() && !fs::exists(root / fs::u8path(f)); f = folderPart(f))
            created.insert(f);

    json log;
    log["vault"] = vault.root();
    log["moves"] = json::array();
    for (const auto& [from, to] : moved) {
        std::string error;
        if (!moveFile(root / fs::u8path(from), root / fs::u8path(to), error)) {
            result.errors.push_back(concat({"Couldn't move ", from, ": ", error}));
            continue;
        }
        log["moves"].push_back({{"from", from}, {"to", to}});
        if (attachments.count(from))
            ++result.attachmentsMoved;
        else
            ++result.moved;
    }
    log["modified"] = json::object();
    for (const auto& [finalPath, text] : newTexts) {
        std::string error;
        const std::string abs = (root / fs::u8path(finalPath)).u8string();
        if (!writeFileAtomic(abs, text, &error))
            result.errors.push_back(concat({"Couldn't update links in ", finalPath, ": ", error}));
    }
    // Stamps of every touched file, so undo can tell if something changed since.
    for (const auto& m : log["moves"])
        log["modified"][m["to"].get<std::string>()] =
            stampJson(fileStamp((root / fs::u8path(m["to"].get<std::string>())).u8string()));
    for (const auto& [finalPath, text] : newTexts)
        log["modified"][finalPath] = stampJson(fileStamp((root / fs::u8path(finalPath)).u8string()));
    log["created"] = std::vector<std::string>(created.begin(), created.end());
    std::string error;
    writeFileAtomic((logDir / "log.json").u8string(), log.dump(2), &error);
    result.logDir = logDir.u8string();
    return result;
}

ReorgResult undoReorganization(const std::string& vaultRoot, const std::string& logDir) {
    ReorgResult result;
    const auto text = readFile((fs::u8path(logDir) / "log.json").u8string());
    if (!text) {
        result.errors.push_back("No move log in " + logDir);
        return result;
    }
    json log = json::parse(*text, nullptr, false);
    if (log.is_discarded() || log.value("undone", false)) {
        result.errors.emplace_back(log.is_discarded() ? "The move log is damaged." : "Already undone.");
        return result;
    }
    const fs::path root = fs::u8path(vaultRoot);
    const json modified = log.value("modified", json::object());
    auto unchanged = [&](const std::string& path) {
        const auto it = modified.find(path);
        return it == modified.end() || sameStamp(*it, fileStamp((root / fs::u8path(path)).u8string()));
    };
    std::set<std::string> movedBack;
    for (const auto& m : log.value("moves", json::array())) {
        const std::string from = m.value("from", ""), to = m.value("to", "");
        if (!fs::exists(root / fs::u8path(to))) {
            result.errors.push_back(to + " is gone; skipped.");
            continue;
        }
        if (fs::exists(root / fs::u8path(from))) {
            result.errors.push_back(concat({from, " exists again; left ", to, " where it is."}));
            continue;
        }
        const bool same = unchanged(to);
        std::string error;
        if (!moveFile(root / fs::u8path(to), root / fs::u8path(from), error)) {
            result.errors.push_back(concat({"Couldn't move back ", to, ": ", error}));
            continue;
        }
        ++result.moved;
        movedBack.insert(from);
        // Restore the original content (links) unless edited since the reorganization.
        const fs::path backup = fs::u8path(logDir) / "files" / fs::u8path(from);
        if (same && fs::exists(backup)) {
            std::error_code ec;
            fs::copy_file(backup, root / fs::u8path(from), fs::copy_options::overwrite_existing, ec);
        } else if (!same) {
            result.errors.push_back(from + " was edited after the move; its links were kept as they are now.");
        }
    }
    // Notes that only had links rewritten.
    for (auto it = modified.begin(); it != modified.end(); ++it) {
        const std::string& path = it.key();
        if (movedBack.count(path)) continue;
        bool wasMoveTarget = false;
        for (const auto& m : log.value("moves", json::array())) wasMoveTarget |= m.value("to", "") == path;
        if (wasMoveTarget) continue;
        const fs::path backup = fs::u8path(logDir) / "files" / fs::u8path(path);
        if (!fs::exists(backup)) continue;
        if (!unchanged(path)) {
            result.errors.push_back(path + " was edited after the reorganization; left as it is.");
            continue;
        }
        std::error_code ec;
        fs::copy_file(backup, root / fs::u8path(path), fs::copy_options::overwrite_existing, ec);
        if (!ec) ++result.linksRewritten;
    }
    // Remove folders the reorganization created, if they're empty now (deepest first).
    std::vector<std::string> created = log.value("created", std::vector<std::string>{});
    std::sort(created.begin(), created.end(),
              [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
    for (const auto& f : created) {
        std::error_code ec;
        if (fs::is_directory(root / fs::u8path(f), ec) && fs::is_empty(root / fs::u8path(f), ec))
            fs::remove(root / fs::u8path(f), ec);
    }
    log["undone"] = true;
    std::string error;
    writeFileAtomic((fs::u8path(logDir) / "log.json").u8string(), log.dump(2), &error);
    result.logDir = logDir;
    return result;
}

std::vector<std::string> listReorganizations(const std::string& backupRoot) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(backupRoot), ec)) {
        const auto text = readFile((entry.path() / "log.json").u8string());
        if (!text) continue;
        const json log = json::parse(*text, nullptr, false);
        if (!log.is_discarded() && !log.value("undone", false)) out.push_back(entry.path().u8string());
    }
    std::sort(out.rbegin(), out.rend());
    return out;
}

int reorganizationSize(const std::string& logDir) {
    const auto text = readFile((fs::u8path(logDir) / "log.json").u8string());
    if (!text) return 0;
    const json log = json::parse(*text, nullptr, false);
    return log.is_discarded() ? 0 : static_cast<int>(log.value("moves", json::array()).size());
}

} // namespace dnd
