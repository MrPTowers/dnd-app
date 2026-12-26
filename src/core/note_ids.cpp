#include "core/note_ids.h"

#include "core/note_links.h"
#include "core/reorganize.h"
#include "core/rng.h"
#include "core/storage.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <set>

namespace dnd {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

constexpr std::size_t kMostFormer = 8;

std::string withoutMd(const std::string& path) {
    return path.size() > 3 && toLower(path.substr(path.size() - 3)) == ".md" ? path.substr(0, path.size() - 3) : path;
}
std::string fileName(const std::string& path) { return path.substr(path.rfind('/') + 1); }
std::string folderOf(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::vector<std::string> strings(const json& j) {
    std::vector<std::string> out;
    if (j.is_array())
        for (const auto& s : j)
            if (s.is_string()) out.push_back(s.get<std::string>());
    return out;
}

} // namespace

std::string worldSettingsPath(const std::string& world) {
    return (world.empty() ? "" : world + "/") + "DnD Toolbox/World.json";
}

WorldSettings parseWorldSettings(const std::string& text) {
    WorldSettings s;
    json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return s;
    if (const auto it = j.find("noteIds"); it != j.end() && it->is_boolean()) s.noteIds = it->get<bool>();
    j.erase("noteIds");
    if (!j.empty()) s.other = j.dump();
    return s;
}

std::string serializeWorldSettings(const WorldSettings& s) {
    json j = json::parse(s.other, nullptr, false);
    if (!j.is_object()) j = json::object();
    j["noteIds"] = s.noteIds;
    return j.dump(2) + "\n";
}

bool noteTakesId(const std::string& path, const WorldScope& scope) {
    return !isProtectedFolder(folderOf(path)) && scope.inside(path);
}

std::map<std::string, std::vector<std::string>> sharedNoteIds(const VaultIndex& vault, const KnownNotes& known) {
    std::map<std::string, std::vector<std::string>> out;
    for (const VaultNote& n : vault.notes())
        if (!n.id.empty() && !known.count(n.id)) out[n.id].push_back(n.path);
    for (auto it = out.begin(); it != out.end();) it = it->second.size() < 2 ? out.erase(it) : std::next(it);
    return out;
}

bool learnKnownNotes(const VaultIndex& vault, KnownNotes& known) {
    bool changed = false;
    const auto shared = sharedNoteIds(vault, known);
    for (const VaultNote& n : vault.notes()) {
        if (n.id.empty() || shared.count(n.id)) continue;
        KnownNote& k = known[n.id];
        if (k.path == n.path) continue;
        // Still where it was: this one is a copy.
        if (const VaultNote* there = k.path.empty() ? nullptr : vault.find(k.path); there && there->id == n.id)
            continue;
        if (!k.path.empty()) {
            const std::string was = withoutMd(k.path);
            k.former.erase(std::remove(k.former.begin(), k.former.end(), was), k.former.end());
            k.former.push_back(was);
            if (k.former.size() > kMostFormer) k.former.erase(k.former.begin());
        }
        k.path = n.path;
        changed = true;
    }
    return changed;
}

const VaultNote* formerlyCalled(const VaultIndex& vault, const KnownNotes& known, const std::string& target) {
    const std::string wanted = toLower(trim(target));
    if (wanted.empty()) return nullptr;
    const bool path = wanted.find('/') != std::string::npos;
    const VaultNote* found = nullptr;
    for (const auto& [id, k] : known)
        for (const std::string& was : k.former) {
            const std::string name = toLower(was);
            if ((path ? name : fileName(name)) != wanted) continue;
            const VaultNote* n = vault.find(k.path);
            if (!n || n->id != id || n == found) continue;
            if (found) return nullptr;
            found = n;
        }
    return found;
}

std::string noteIdMemoryFile(const std::string& vaultRoot) {
    std::uint64_t h = 14695981039346656037ull; // FNV-1a
    for (const char c : vaultRoot) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    static const char* kHex = "0123456789abcdef";
    std::string name;
    for (int i = 0; i < 16; ++i, h >>= 4) name += kHex[h & 15];
    return "note-ids/" + name + ".json";
}

NoteIdMemory parseNoteIdMemory(const std::string& text) {
    NoteIdMemory m;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return m;
    if (const auto it = j.find("later"); it != j.end()) m.later = strings(*it);
    if (const auto it = j.find("notes"); it != j.end() && it->is_object())
        for (const auto& [id, paths] : it->items()) {
            auto all = strings(paths); // where it is now, then the ones before
            if (!validNoteId(id) || all.empty()) continue;
            KnownNote& k = m.known[id];
            k.path = all.front();
            k.former.assign(all.begin() + 1, all.end());
        }
    return m;
}

std::string serializeNoteIdMemory(const NoteIdMemory& m) {
    json j = {{"later", m.later}, {"notes", json::object()}};
    for (const auto& [id, k] : m.known) {
        std::vector<std::string> all = {k.path};
        all.insert(all.end(), k.former.begin(), k.former.end());
        j["notes"][id] = all;
    }
    return j.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
}

NoteIdPlan planNoteIds(const VaultIndex& vault, const WorldScope& scope, const KnownNotes& known) {
    NoteIdPlan plan;
    for (const VaultNote& n : vault.notes()) {
        if (!noteTakesId(n.path, scope)) continue;
        if (!n.id.empty()) {
            // Another note has this ID, and it's the one this computer has seen with it.
            const auto k = known.find(n.id);
            if (k == known.end() || k->second.path == n.path) continue;
            const VaultNote* first = vault.find(k->second.path);
            if (!first || first->id != n.id) continue;
        }
        const auto text = vault.text(n.path);
        if (!text) continue;
        (withNoteId(*text, "a0000000") ? plan.give : plan.cannot).push_back(n.path);
    }
    return plan;
}

std::map<std::string, std::string> renamedLinks(const VaultIndex& vault, const KnownNotes& known) {
    std::map<std::string, std::string> out;
    const auto nameNow = [&](const FileLink& link, const std::string& from) -> std::string {
        if (link.kind != LinkKind::Note) return link.target;
        if (const std::string now = freshLinkName(vault, link, from); now != link.target) return now;
        if (vault.resolve(link.target, from)) return link.target;
        const VaultNote* note = formerlyCalled(vault, known, link.target);
        return note ? freshLinkName(vault, {link.place, link.kind, link.target, note->id}, from) : link.target;
    };
    for (const VaultMapFile& m : vault.mapFiles()) {
        if (std::none_of(m.links.begin(), m.links.end(),
                         [&](const FileLink& link) { return nameNow(link, m.path) != link.target; }))
            continue; // most of them: no need to read the painted data
        if (const auto bytes = readFile(vault.absolutePath(m.path)))
            if (std::string fresh = editWorldMapLinks(*bytes, [&](const FileLink& l) { return nameNow(l, m.path); });
                fresh != *bytes)
                out[m.path] = std::move(fresh);
    }
    for (const VaultNote& n : vault.notes()) {
        if (isProtectedFolder(n.folder)) continue;
        const auto text = vault.text(n.path);
        if (!text) continue;
        std::string fresh = editNoteLinks(*text, [&](const FileLink& link) { return nameNow(link, n.path); });
        if (fresh != *text) out[n.path] = std::move(fresh);
    }
    return out;
}

NoteIdResult giveNoteIds(const std::string& vaultRoot, const std::vector<std::string>& paths,
                         const std::vector<std::string>& taken, const std::string& backupFolder, Rng& rng,
                         NoteIdWork& work) {
    NoteIdResult result;
    std::set<std::string> used(taken.begin(), taken.end());
    const fs::path root = fs::u8path(vaultRoot), backup = fs::u8path(backupFolder);
    for (const std::string& path : paths) {
        if (work.stop) break;
        const std::string file = (root / fs::u8path(path)).u8string();
        const FileStamp stamp = fileStamp(file);
        const auto text = readFile(file);
        std::string id = newNoteId(rng);
        while (!used.insert(id).second) id = newNoteId(rng);
        const auto fresh = text ? withNoteId(*text, id) : std::nullopt;
        if (!fresh) {
            result.skipped.push_back(path);
            ++work.done;
            continue;
        }
        std::string error;
        if (!writeFileAtomic((backup / fs::u8path(path)).u8string(), *text, &error)) {
            result.error = "Couldn't make the backup: " + error;
            break;
        }
        if (saveIfUnchanged(file, *fresh, stamp, nullptr, &error) == SaveResult::Saved)
            ++result.given;
        else
            result.skipped.push_back(path);
        ++work.done;
    }
    return result;
}

} // namespace dnd
