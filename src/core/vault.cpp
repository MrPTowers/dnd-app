#include "core/vault.h"

#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <system_error>

namespace dnd {

namespace fs = std::filesystem;

namespace {

bool isAttachment(const fs::path& p) {
    // A plain array, not a static std::set: the background scan can still be running while the app exits, and
    // a set destroyed at exit would crash it.
    static constexpr const char* kExtensions[] = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".svg", ".pdf"};
    const std::string ext = toLower(p.extension().u8string());
    return std::any_of(std::begin(kExtensions), std::end(kExtensions), [&ext](const char* e) { return ext == e; });
}

bool hiddenDirectory(const fs::path& p) {
    const std::string name = p.filename().u8string();
    return !name.empty() && name[0] == '.'; // .obsidian, .trash, .git
}

std::string stripMd(std::string s) {
    if (s.size() > 3 && toLower(s.substr(s.size() - 3)) == ".md") s.resize(s.size() - 3);
    return s;
}

// #tags written in the body (outside code), e.g. "#npc" or "#dnd/session".
void collectInlineTags(const std::string& body, std::vector<std::string>& tags) {
    bool inFence = false;
    std::istringstream in(body);
    std::string line;
    while (std::getline(in, line)) {
        if (trim(line).rfind("```", 0) == 0) {
            inFence = !inFence;
            continue;
        }
        if (inFence) continue;
        bool inCode = false;
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '`') inCode = !inCode;
            if (inCode || line[i] != '#') continue;
            const bool start = i == 0 || std::isspace(static_cast<unsigned char>(line[i - 1]));
            if (!start || i + 1 >= line.size() || !std::isalpha(static_cast<unsigned char>(line[i + 1]))) continue;
            std::size_t end = i + 1;
            while (end < line.size() && (std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '_' ||
                                         line[end] == '-' || line[end] == '/'))
                ++end;
            const std::string tag = line.substr(i + 1, end - i - 1);
            if (std::find(tags.begin(), tags.end(), tag) == tags.end()) tags.push_back(tag);
            i = end;
        }
    }
}

int commonPrefixDepth(const std::string& a, const std::string& b) {
    int depth = 0;
    std::size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) {
        if (a[i] == '/') ++depth;
        ++i;
    }
    return depth;
}

} // namespace

std::vector<WikiLink> parseWikiLinks(const std::string& markdown) {
    std::vector<WikiLink> links;
    bool inFence = false;
    std::istringstream in(markdown);
    std::string line;
    while (std::getline(in, line)) {
        if (trim(line).rfind("```", 0) == 0) {
            inFence = !inFence;
            continue;
        }
        if (inFence) continue;
        std::size_t pos = 0;
        while ((pos = line.find("[[", pos)) != std::string::npos) {
            const std::size_t close = line.find("]]", pos + 2);
            if (close == std::string::npos) break;
            WikiLink link;
            link.embed = pos > 0 && line[pos - 1] == '!';
            std::string inner = line.substr(pos + 2, close - pos - 2);
            const auto bar = inner.find('|');
            if (bar != std::string::npos) {
                link.alias = trim(inner.substr(bar + 1));
                inner = inner.substr(0, bar);
            }
            const auto hash = inner.find('#');
            if (hash != std::string::npos) {
                link.heading = trim(inner.substr(hash + 1));
                inner = inner.substr(0, hash);
            }
            link.target = stripMd(trim(inner));
            if (!link.target.empty() || !link.heading.empty()) links.push_back(link);
            pos = close + 2;
        }
    }
    return links;
}

bool isObsidianVaultPath(const std::string& path) {
    std::error_code ec;
    return !path.empty() && fs::is_directory(fs::u8path(path) / ".obsidian", ec);
}

bool VaultIndex::open(const std::string& root) {
    close();
    std::error_code ec;
    if (root.empty() || !fs::is_directory(fs::u8path(root), ec)) return false;
    root_ = root;
    refresh();
    return true;
}

void VaultIndex::close() {
    root_.clear();
    notes_.clear();
    texts_.clear();
    attachments_.clear();
    ++generation_;
}

std::string VaultIndex::absolutePath(const std::string& relativePath) const {
    return (fs::u8path(root_) / fs::u8path(relativePath)).u8string();
}

void VaultIndex::indexFile(const std::string& relativePath) {
    const std::string full = absolutePath(relativePath);
    const auto text = readFile(full);
    if (!text) return;
    VaultNote note;
    note.path = relativePath;
    const fs::path p = fs::u8path(relativePath);
    note.title = p.stem().u8string();
    note.folder = p.parent_path().generic_u8string();
    const Note parsed = Note::parse(*text);
    note.tags = parsed.tags();
    collectInlineTags(parsed.body, note.tags);
    note.aliases = parsed.getList("aliases");
    for (const auto& a : parsed.getList("alias")) note.aliases.push_back(a);
    note.links = parseWikiLinks(parsed.body);
    for (const auto& prop : parsed.properties()) // links in properties ("pc-note: [[Elm]]") count too
        for (const auto& value :
             prop.kind == NoteProperty::Kind::List ? prop.items : std::vector<std::string>{prop.value})
            for (auto& l : parseWikiLinks(value)) note.links.push_back(l);
    note.stamp = fileStamp(full);
    texts_[relativePath] = *text;

    const auto it =
        std::find_if(notes_.begin(), notes_.end(), [&](const VaultNote& n) { return n.path == relativePath; });
    if (it != notes_.end())
        *it = std::move(note);
    else
        notes_.push_back(std::move(note));
}

bool VaultIndex::refresh() {
    if (root_.empty()) return false;
    const fs::path root = fs::u8path(root_);
    std::set<std::string> seen;
    std::vector<std::string> attachments;
    bool changed = false;
    std::error_code ec;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; it != end; it.increment(ec)) {
        if (ec) break;
        if (it->is_directory(ec)) {
            if (hiddenDirectory(it->path())) it.disable_recursion_pending();
            continue;
        }
        const std::string rel = fs::relative(it->path(), root, ec).generic_u8string();
        if (isAttachment(it->path())) {
            attachments.push_back(rel);
            continue;
        }
        if (it->path().extension() != ".md") continue;
        seen.insert(rel);
        const VaultNote* existing = find(rel);
        if (!existing || existing->stamp != fileStamp(it->path().u8string())) {
            indexFile(rel);
            changed = true;
        }
    }
    const auto before = notes_.size();
    notes_.erase(std::remove_if(notes_.begin(), notes_.end(), [&](const VaultNote& n) { return !seen.count(n.path); }),
                 notes_.end());
    for (auto t = texts_.begin(); t != texts_.end();) t = seen.count(t->first) ? std::next(t) : texts_.erase(t);
    changed |= notes_.size() != before;
    std::sort(attachments.begin(), attachments.end());
    changed |= attachments != attachments_;
    attachments_ = std::move(attachments);
    if (changed) {
        std::sort(notes_.begin(), notes_.end(), [](const VaultNote& a, const VaultNote& b) { return a.path < b.path; });
        ++generation_;
    }
    return changed;
}

const VaultNote* VaultIndex::find(const std::string& path) const {
    for (const auto& n : notes_)
        if (n.path == path) return &n;
    return nullptr;
}

bool VaultIndex::setText(const std::string& path, const std::string& text) {
    const auto it = texts_.find(path);
    if (it == texts_.end()) return false;
    it->second = text;
    return true;
}

std::string VaultIndex::relativePath(const std::string& absolute) const {
    if (root_.empty()) return "";
    std::string a = absolute, r = root_;
    std::replace(a.begin(), a.end(), '\\', '/');
    std::replace(r.begin(), r.end(), '\\', '/');
    while (!r.empty() && r.back() == '/') r.pop_back();
    if (a.size() <= r.size() + 1 || a.compare(0, r.size(), r) != 0 || a[r.size()] != '/') return "";
    return a.substr(r.size() + 1);
}

std::optional<std::string> VaultIndex::text(const std::string& path) const {
    const auto it = texts_.find(path);
    if (it == texts_.end()) return std::nullopt;
    return it->second;
}

const VaultNote* VaultIndex::resolve(const std::string& rawTarget, const std::string& fromPath) const {
    const std::string target = toLower(stripMd(trim(rawTarget)));
    if (target.empty()) return nullptr;
    const std::string fromFolder = fs::u8path(fromPath).parent_path().generic_u8string();
    const VaultNote* best = nullptr;
    int bestScore = -1;
    for (const auto& n : notes_) {
        const std::string pathNoExt = toLower(stripMd(n.path));
        int score = -1;
        if (pathNoExt == target)
            score = 1000; // full relative path
        else if (target.find('/') != std::string::npos && pathNoExt.size() > target.size() &&
                 pathNoExt.compare(pathNoExt.size() - target.size(), target.size(), target) == 0 &&
                 pathNoExt[pathNoExt.size() - target.size() - 1] == '/')
            score = 900; // partial path "Characters/Medire"
        else if (toLower(n.title) == target)
            score = 500;
        else if (std::any_of(n.aliases.begin(), n.aliases.end(),
                             [&](const std::string& a) { return toLower(a) == target; }))
            score = 400;
        if (score < 0) continue;
        // Prefer notes near the linking note, then shorter paths (like Obsidian).
        score += commonPrefixDepth(n.folder + "/", fromFolder + "/") * 10 - static_cast<int>(n.path.size() / 20);
        if (score > bestScore) {
            best = &n;
            bestScore = score;
        }
    }
    return best;
}

std::string VaultIndex::resolveAttachment(const std::string& rawTarget, const std::string& fromPath) const {
    const std::string target = toLower(trim(rawTarget));
    if (target.empty()) return "";
    const std::string fromFolder = fs::u8path(fromPath).parent_path().generic_u8string();
    std::string best;
    int bestScore = -1;
    for (const std::string& a : attachments_) {
        const std::string lower = toLower(a);
        const std::string name = toLower(fs::u8path(a).filename().u8string());
        int score = -1;
        if (lower == target)
            score = 1000;
        else if (lower.size() > target.size() &&
                 lower.compare(lower.size() - target.size(), target.size(), target) == 0 &&
                 lower[lower.size() - target.size() - 1] == '/')
            score = 900;
        else if (name == target)
            score = 500;
        if (score < 0) continue;
        score += commonPrefixDepth(a, fromFolder + "/") * 10;
        if (score > bestScore) {
            best = a;
            bestScore = score;
        }
    }
    return best;
}

std::vector<const VaultNote*> VaultIndex::backlinks(const std::string& path) const {
    std::vector<const VaultNote*> result;
    for (const auto& n : notes_) {
        if (n.path == path) continue;
        for (const auto& link : n.links) {
            const VaultNote* target = resolve(link.target, n.path);
            if (target && target->path == path) {
                result.push_back(&n);
                break;
            }
        }
    }
    return result;
}

std::vector<const VaultNote*> VaultIndex::withTag(const std::string& tag) const {
    std::vector<const VaultNote*> result;
    const std::string wanted = toLower(tag);
    for (const auto& n : notes_)
        for (const auto& t : n.tags) {
            const std::string lower = toLower(t);
            if (lower == wanted || lower.rfind(wanted + "/", 0) == 0) {
                result.push_back(&n);
                break;
            }
        }
    return result;
}

std::vector<VaultIndex::SearchHit> VaultIndex::search(const std::string& rawQuery, std::size_t limit) const {
    std::vector<SearchHit> hits;
    const std::string query = toLower(trim(rawQuery));
    if (query.empty()) return hits;
    for (const auto& n : notes_) {
        int score = 0;
        std::string snippet;
        const std::string title = toLower(n.title);
        if (title == query)
            score += 200;
        else if (title.rfind(query, 0) == 0)
            score += 150;
        else if (title.find(query) != std::string::npos)
            score += 100;
        for (const auto& a : n.aliases)
            if (toLower(a).find(query) != std::string::npos) score = std::max(score, 80);
        for (const auto& t : n.tags)
            if (toLower(t) == query) score += 60;
        if (const auto it = texts_.find(n.path); it != texts_.end()) {
            const std::string body = toLower(it->second);
            std::size_t pos = body.find(query);
            int count = 0;
            while (pos != std::string::npos && count < 20) {
                if (snippet.empty()) {
                    const std::size_t lineStart = it->second.rfind('\n', pos);
                    const std::size_t from = lineStart == std::string::npos ? 0 : lineStart + 1;
                    std::size_t to = it->second.find('\n', pos);
                    if (to == std::string::npos) to = it->second.size();
                    snippet = trim(it->second.substr(from, to - from));
                    if (snippet.size() > 140) {
                        const std::size_t centre = pos - from;
                        const std::size_t start = centre > 60 ? centre - 60 : 0;
                        snippet = (start > 0 ? "..." : "") + snippet.substr(start, 130) + "...";
                    }
                }
                ++count;
                pos = body.find(query, pos + query.size());
            }
            score += count > 0 ? 10 + count : 0;
        }
        if (score > 0) hits.push_back({&n, score, snippet});
    }
    std::stable_sort(hits.begin(), hits.end(),
                     [](const SearchHit& a, const SearchHit& b) { return a.score > b.score; });
    if (hits.size() > limit) hits.resize(limit);
    return hits;
}

std::vector<std::string> VaultIndex::folders() const {
    std::set<std::string> result;
    for (const auto& n : notes_) {
        std::string folder = n.folder;
        while (!folder.empty()) {
            result.insert(folder);
            const auto slash = folder.find_last_of('/');
            folder = slash == std::string::npos ? "" : folder.substr(0, slash);
        }
    }
    return {result.begin(), result.end()};
}

namespace {
bool isTemplateNote(const VaultNote& n) { return n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0; }
std::string lowerTag(std::string t) {
    std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return t;
}
} // namespace

std::string templateForFolder(const VaultIndex& vault, const std::string& folder) {
    if (folder.empty() || folder == "Templates" || folder.rfind("Templates/", 0) == 0) return "";
    std::map<std::string, int> counts;
    int notes = 0;
    for (const auto& n : vault.notes()) {
        if (n.folder != folder) continue;
        ++notes;
        for (const auto& t : n.tags) ++counts[lowerTag(t)];
    }
    std::string best;
    int bestCount = 0;
    for (const auto& n : vault.notes()) {
        if (!isTemplateNote(n) || n.tags.empty()) continue;
        const auto it = counts.find(lowerTag(n.tags.front()));
        if (it != counts.end() && it->second > bestCount) {
            best = n.path;
            bestCount = it->second;
        }
    }
    return bestCount * 2 >= notes ? best : ""; // at least half the folder's notes
}

std::string folderForTemplate(const VaultIndex& vault, const std::string& templatePath) {
    const VaultNote* tpl = vault.find(templatePath);
    if (!tpl || tpl->tags.empty()) return "";
    const std::string tag = lowerTag(tpl->tags.front());
    std::map<std::string, int> counts;
    for (const auto& n : vault.notes()) {
        if (isTemplateNote(n)) continue;
        for (const auto& t : n.tags)
            if (lowerTag(t) == tag) ++counts[n.folder];
    }
    std::string best;
    int bestCount = 0;
    for (const auto& [folder, count] : counts)
        if (count > bestCount) best = folder, bestCount = count;
    return best;
}

} // namespace dnd
