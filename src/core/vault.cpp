#include "core/vault.h"

#include "core/text.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <thread>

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
                inner = inner.substr(0, bar > 0 && inner[bar - 1] == '\\' ? bar - 1 : bar); // "\|" in a table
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

bool isTableNote(const VaultNote& note) {
    for (const auto& t : note.tags)
        if (containsIgnoreCase(t, "table")) return true;
    const std::string folder = toLower(note.folder);
    return folder.find("tables") != std::string::npos || folder.find("random") != std::string::npos;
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
    mapFiles_.clear();
    reindex();
    ++generation_;
}

std::string VaultIndex::absolutePath(const std::string& relativePath) const {
    return (fs::u8path(root_) / fs::u8path(relativePath)).u8string();
}

namespace {
// Reads and parses one note (on a scan thread); false when it can't be read.
bool scanNote(const fs::path& full, const std::string& relativePath, const FileStamp& stamp, VaultNote& note,
              std::string& text) {
    auto read = readFile(full.u8string());
    if (!read) return false;
    text = std::move(*read);
    note.path = relativePath;
    const fs::path p = fs::u8path(relativePath);
    note.title = p.stem().u8string();
    note.folder = p.parent_path().generic_u8string();
    const Note parsed = Note::parse(text);
    note.tags = parsed.tags();
    note.propertyTags = static_cast<int>(note.tags.size());
    collectInlineTags(parsed.body, note.tags);
    note.aliases = parsed.getList("aliases");
    for (const auto& a : parsed.getList("alias")) note.aliases.push_back(a);
    note.links = parseWikiLinks(parsed.body);
    for (const auto& prop : parsed.properties()) // links in properties ("pc-note: [[Elm]]") count too
        for (const auto& value :
             prop.kind == NoteProperty::Kind::List ? prop.items : std::vector<std::string>{prop.value})
            for (auto& l : parseWikiLinks(value)) note.links.push_back(l);
    note.blockLinks = noteBlockLinks(text);
    if (const std::string id = parsed.get(kNoteIdKey, ""); validNoteId(id)) note.id = id;
    note.stamp = stamp;
    return true;
}

// The start of a map maker's file, up to where the painted data begins.
std::string mapFileHead(const fs::path& full) {
    std::ifstream in(full, std::ios::binary);
    std::string magic, head;
    if (!std::getline(in, magic) || magic.size() > 40 || !std::getline(in, head)) return "";
    return magic + "\n" + head;
}

// Runs work(i) for i in [0, count) on a few threads: over a network drive or WSL's /mnt/c each file costs a round
// trip, and several at once hide most of the wait (#463).
template <typename Work>
void parallelFor(std::size_t count, Work work) {
    const std::size_t threads =
        std::min<std::size_t>(count / 16 + 1, std::max(2u, std::min(8u, std::thread::hardware_concurrency())));
    if (threads <= 1) {
        for (std::size_t i = 0; i < count; ++i) work(i);
        return;
    }
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> pool;
    for (std::size_t t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (std::size_t i = next++; i < count; i = next++) work(i);
        });
    for (auto& t : pool) t.join();
}
} // namespace

void VaultIndex::reindex() {
    backlinks_.clear();
    backlinksBuilt_ = false;
    byPath_.clear();
    byTitle_.clear();
    byAlias_.clear();
    byId_.clear();
    lowerPaths_.assign(notes_.size(), {});
    lowerTitles_.assign(notes_.size(), {});
    for (std::size_t i = 0; i < notes_.size(); ++i) {
        const VaultNote& n = notes_[i];
        byPath_[n.path] = i;
        lowerPaths_[i] = toLower(stripMd(n.path));
        lowerTitles_[i] = toLower(n.title);
        byTitle_[lowerTitles_[i]].push_back(i);
        if (!n.id.empty()) byId_[n.id].push_back(i);
        for (const auto& a : n.aliases) {
            auto& list = byAlias_[toLower(a)];
            if (list.empty() || list.back() != i) list.push_back(i);
        }
    }
}

bool VaultIndex::refresh() {
    if (root_.empty()) return false;
    fs::path root = fs::u8path(root_);
    if (!root.has_filename() && root.has_parent_path() && root != root.root_path())
        root = root.parent_path();                       // "vault/"
    std::vector<std::pair<fs::path, std::string>> files; // markdown notes: full path, relative path
    std::vector<std::string> attachments;
    std::vector<VaultMapFile> maps;
    std::error_code ec;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; it != end; it.increment(ec)) {
        if (ec) break;
        if (it->is_directory(ec)) {
            if (hiddenDirectory(it->path())) it.disable_recursion_pending();
            continue;
        }
        const std::string rel = it->path().lexically_relative(root).generic_u8string(); // no file system calls (#463)
        if (isAttachment(it->path())) {
            attachments.push_back(rel);
            continue;
        }
        if (it->path().extension() == ".worldmap") {
            maps.push_back({rel, {}, fileStamp(it->path().u8string())});
            continue;
        }
        if (it->path().extension() != ".md") continue;
        files.emplace_back(it->path(), rel);
    }
    // Stamp every note and read the new or changed ones, a few at a time.
    struct Scanned {
        bool fresh = false; // new or changed, and read
        bool gone = false;  // couldn't be read
        VaultNote note;
        std::string text, lowered;
    };
    std::vector<Scanned> scanned(files.size());
    parallelFor(files.size(), [&](std::size_t i) {
        const auto& [full, rel] = files[i];
        const FileStamp stamp = fileStamp(full.u8string());
        const VaultNote* existing = find(rel);
        if (existing && existing->stamp == stamp) return;
        if (scanNote(full, rel, stamp, scanned[i].note, scanned[i].text)) {
            scanned[i].fresh = true;
            scanned[i].lowered = toLower(scanned[i].text);
        } else
            scanned[i].gone = !existing;
    });
    bool changed = false;
    std::vector<VaultNote> notes;
    notes.reserve(files.size());
    std::map<std::string, std::shared_ptr<const NoteText>> texts;
    for (std::size_t i = 0; i < files.size(); ++i) {
        const std::string& rel = files[i].second;
        if (scanned[i].fresh) {
            changed = true;
            notes.push_back(std::move(scanned[i].note));
            texts[rel] =
                std::make_shared<const NoteText>(NoteText{std::move(scanned[i].text), std::move(scanned[i].lowered)});
        } else if (!scanned[i].gone) {
            const auto at = byPath_.find(rel);
            if (at == byPath_.end()) continue;
            notes.push_back(std::move(notes_[at->second]));
            if (auto t = texts_.find(rel); t != texts_.end()) texts[rel] = std::move(t->second);
        }
    }
    changed |= notes.size() != notes_.size();
    std::sort(maps.begin(), maps.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
    changed |= maps.size() != mapFiles_.size();
    for (VaultMapFile& m : maps) {
        const auto old =
            std::find_if(mapFiles_.begin(), mapFiles_.end(), [&](const auto& o) { return o.path == m.path; });
        if (old != mapFiles_.end() && old->stamp == m.stamp) {
            m.links = std::move(old->links);
            continue;
        }
        m.links = worldMapLinks(mapFileHead(root / fs::u8path(m.path)));
        changed = true;
    }
    mapFiles_ = std::move(maps);
    std::sort(attachments.begin(), attachments.end());
    changed |= attachments != attachments_;
    attachments_ = std::move(attachments);
    std::sort(notes.begin(), notes.end(), [](const VaultNote& a, const VaultNote& b) { return a.path < b.path; });
    notes_ = std::move(notes);
    texts_ = std::move(texts);
    reindex();
    if (changed) ++generation_;
    return changed;
}

const VaultNote* VaultIndex::find(const std::string& path) const {
    const auto it = byPath_.find(path);
    return it == byPath_.end() ? nullptr : &notes_[it->second];
}

bool VaultIndex::setText(const std::string& path, const std::string& text) {
    const auto it = texts_.find(path);
    if (it == texts_.end()) return false;
    it->second = std::make_shared<const NoteText>(NoteText{text, toLower(text)});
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
    if (it == texts_.end() || !it->second) return std::nullopt;
    return it->second->text;
}

const VaultNote* VaultIndex::resolve(const std::string& rawTarget, const std::string& fromPath) const {
    const std::string target = toLower(stripMd(trim(rawTarget)));
    if (target.empty()) return nullptr;
    // Every match has the target's last part as its title (a path or a title), or the whole target as an alias:
    // only those notes are scored (#463), in notes_ order as before.
    const auto slash = target.rfind('/');
    std::vector<std::size_t> candidates;
    if (const auto t = byTitle_.find(slash == std::string::npos ? target : target.substr(slash + 1));
        t != byTitle_.end())
        candidates = t->second;
    if (const auto a = byAlias_.find(target); a != byAlias_.end()) {
        candidates.insert(candidates.end(), a->second.begin(), a->second.end());
        std::sort(candidates.begin(), candidates.end());
        candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    }
    if (candidates.empty()) return nullptr;
    const std::string fromFolder = fs::u8path(fromPath).parent_path().generic_u8string();
    const VaultNote* best = nullptr;
    int bestScore = -1;
    for (const std::size_t i : candidates) {
        const VaultNote& n = notes_[i];
        const std::string& pathNoExt = lowerPaths_[i];
        int score = -1;
        if (pathNoExt == target)
            score = 1000; // full relative path
        else if (target.find('/') != std::string::npos && pathNoExt.size() > target.size() &&
                 pathNoExt.compare(pathNoExt.size() - target.size(), target.size(), target) == 0 &&
                 pathNoExt[pathNoExt.size() - target.size() - 1] == '/')
            score = 900; // partial path "Characters/Medire"
        else if (lowerTitles_[i] == target)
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

const VaultNote* VaultIndex::withId(const std::string& id, const std::string& name) const {
    const auto it = byId_.find(id);
    if (it == byId_.end()) return nullptr;
    const std::string wanted = toLower(name);
    for (const std::size_t i : it->second)
        if (lowerPaths_[i] == wanted) return &notes_[i];
    for (const std::size_t i : it->second)
        if (lowerTitles_[i] == wanted) return &notes_[i];
    return &notes_[it->second.front()];
}

const VaultNote* VaultIndex::follow(const FileLink& link, const std::string& fromPath) const {
    if (const VaultNote* n = link.id.empty() ? nullptr : withId(link.id, link.target)) return n;
    return resolve(link.target, fromPath);
}

const VaultMapFile* VaultIndex::mapFile(const std::string& path) const {
    const auto it = std::find_if(mapFiles_.begin(), mapFiles_.end(),
                                 [&](const VaultMapFile& m) { return equalsIgnoreCase(m.path, path); });
    return it == mapFiles_.end() ? nullptr : &*it;
}

VaultIndex VaultIndex::afterMoving(const std::map<std::string, std::string>& moved) const {
    VaultIndex after = *this;
    const auto now = [&](const std::string& path) {
        const auto it = moved.find(path);
        return it == moved.end() ? path : it->second;
    };
    after.texts_.clear();
    for (VaultNote& n : after.notes_) {
        const auto text = texts_.find(n.path);
        const std::string to = now(n.path);
        if (text != texts_.end()) after.texts_[to] = text->second;
        if (to == n.path) continue;
        const fs::path p = fs::u8path(to);
        n.path = to;
        n.title = p.stem().u8string();
        n.folder = p.parent_path().generic_u8string();
    }
    for (std::string& a : after.attachments_) a = now(a);
    for (VaultMapFile& m : after.mapFiles_) m.path = now(m.path);
    std::sort(after.notes_.begin(), after.notes_.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
    std::sort(after.attachments_.begin(), after.attachments_.end());
    std::sort(after.mapFiles_.begin(), after.mapFiles_.end(),
              [](const auto& a, const auto& b) { return a.path < b.path; });
    after.reindex();
    return after;
}

std::string VaultIndex::linkName(const VaultNote& note) const {
    const auto it = byTitle_.find(toLower(note.title));
    return it == byTitle_.end() || it->second.size() < 2 ? note.title : stripMd(note.path);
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
    if (!backlinksBuilt_) { // every link resolved once, not on every call (#463)
        backlinks_.assign(notes_.size(), {});
        for (std::size_t i = 0; i < notes_.size(); ++i) {
            const auto add = [&](const VaultNote* target) {
                if (!target) return;
                auto& list = backlinks_[static_cast<std::size_t>(target - notes_.data())];
                if (target != &notes_[i] && (list.empty() || list.back() != i)) list.push_back(i);
            };
            for (const auto& link : notes_[i].links) add(resolve(link.target, notes_[i].path));
            for (const auto& link : notes_[i].blockLinks)
                if (link.kind == LinkKind::Note) add(follow(link, notes_[i].path));
        }
        backlinksBuilt_ = true;
    }
    std::vector<const VaultNote*> result;
    const auto it = byPath_.find(path);
    if (it == byPath_.end()) return result;
    for (const std::size_t i : backlinks_[it->second]) result.push_back(&notes_[i]);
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
        if (const auto found = texts_.find(n.path); found != texts_.end() && found->second) {
            const std::string& body = found->second->lowered;
            const std::string& text = found->second->text;
            std::size_t pos = body.find(query);
            int count = 0;
            while (pos != std::string::npos && count < 20) {
                if (snippet.empty()) {
                    const std::size_t lineStart = text.rfind('\n', pos);
                    const std::size_t from = lineStart == std::string::npos ? 0 : lineStart + 1;
                    std::size_t to = text.find('\n', pos);
                    if (to == std::string::npos) to = text.size();
                    snippet = trim(text.substr(from, to - from));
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

std::string folderForTemplate(const VaultIndex& vault, const std::string& templatePath, const WorldScope& scope) {
    const VaultNote* tpl = vault.find(templatePath);
    if (!tpl || tpl->tags.empty()) return "";
    const std::string tag = lowerTag(tpl->tags.front());
    std::map<std::string, int> counts;
    for (const auto& n : vault.notes()) {
        if (isTemplateNote(n) || !scope.has(n.path)) continue;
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
