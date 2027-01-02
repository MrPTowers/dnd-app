#include "core/note_links.h"

#include "core/handout.h"
#include "core/map_route.h"
#include "core/note.h"
#include "core/session_prep.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <filesystem>
#include <nlohmann/json.hpp>

namespace dnd {

namespace {

std::string withoutMd(const std::string& path) {
    return path.size() > 3 && toLower(path.substr(path.size() - 3)) == ".md" ? path.substr(0, path.size() - 3) : path;
}

std::string fileName(const std::string& path) { return path.substr(path.rfind('/') + 1); }

} // namespace

void learnNoteIds(const VaultIndex& vault, const std::vector<std::string>& names, const std::string& fromPath,
                  NoteIds& ids) {
    for (const std::string& name : names) {
        if (name.empty()) continue;
        const auto known = ids.find(name);
        if (known != ids.end() && vault.withId(known->second, name)) continue;
        // With an ID nobody has any more (two computers gave the note one each), the name decides.
        if (const VaultNote* n = vault.resolve(name, fromPath); n && !n->id.empty()) ids[name] = n->id;
    }
}

std::string freshLinkName(const VaultIndex& vault, const FileLink& link, const std::string& fromPath) {
    const VaultNote* note = link.id.empty() ? nullptr : vault.withId(link.id, link.target);
    if (!note || vault.resolve(link.target, fromPath) == note) return link.target;
    const std::string name = vault.linkName(*note);
    return vault.resolve(name, fromPath) == note ? name : withoutMd(note->path);
}

namespace {
template <typename Each>
bool freshNames(const VaultIndex& vault, NoteIds& ids, const std::string& fromPath, Each each) {
    bool changed = false;
    std::vector<std::string> names;
    each([&](std::string& name) {
        if (name.empty()) return;
        const auto id = ids.find(name);
        std::string now =
            freshLinkName(vault, {LinkPlace::Map, LinkKind::Note, name, id == ids.end() ? "" : id->second}, fromPath);
        if (now != name) {
            ids[now] = id->second;
            name = std::move(now);
            changed = true;
        }
        names.push_back(name);
    });
    learnNoteIds(vault, names, fromPath, ids);
    return changed;
}
} // namespace

bool followNotes(const VaultIndex& vault, WorldMapFile& map, const std::string& fromPath) {
    return freshNames(vault, map.noteIds, fromPath, [&](const auto& fresh) {
        fresh(map.town);
        for (auto& s : map.stamps) fresh(s.note);
        for (auto& l : map.labels) fresh(l.note);
        for (auto& g : map.paint.regions) fresh(g.note);
        for (auto& p : map.placed) fresh(p.note);
    });
}

bool followNotes(const VaultIndex& vault, MapPlaces& places, const std::string& fromPath) {
    return freshNames(vault, places.noteIds, fromPath, [&](const auto& fresh) {
        fresh(places.town);
        for (auto& p : places.places) fresh(p.note);
    });
}

RelinkedFiles relinkVault(const VaultIndex& vault, const MovedFiles& moved) {
    RelinkedFiles out;
    const VaultIndex after = vault.afterMoving(moved);
    const auto now = [&](const std::string& path) {
        const auto it = moved.find(path);
        return it == moved.end() ? path : it->second;
    };
    // The edit for the links of one file.
    const auto editFor = [&](const std::string& oldPath, int& count) {
        return [&, oldPath, newPath = now(oldPath)](const FileLink& link) -> std::string {
            const auto changed = [&](const std::string& to) {
                if (to != link.target) ++count;
                return to;
            };
            const std::string& t = link.target;
            const bool path = t.find('/') != std::string::npos;
            if (link.kind == LinkKind::NotePath || link.kind == LinkKind::BattleMap) return changed(now(t));
            if (link.kind == LinkKind::Beside) { // it can only name what is in its folder
                const auto slash = oldPath.rfind('/');
                const std::string was = slash == std::string::npos ? t : oldPath.substr(0, slash + 1) + t;
                return changed(fileName(now(was)));
            }
            if (link.kind == LinkKind::File || link.kind == LinkKind::OwnFile) {
                std::string was = vault.resolveAttachment(t, oldPath);
                if (const auto* m = was.empty() ? vault.mapFile(t) : nullptr) was = m->path;
                if (!was.empty()) {
                    const std::string to = now(was);
                    if (after.resolveAttachment(t, newPath) == to || equalsIgnoreCase(t, to)) return t;
                    const std::string name = fileName(to);
                    return changed(!path && after.resolveAttachment(name, newPath) == to ? name : to);
                }
            }
            const VaultNote* was = vault.follow(link, oldPath);
            if (!was) return t;
            const std::string to = now(was->path);
            const auto leads = [&](const std::string& name) {
                const VaultNote* n = after.resolve(name, newPath);
                return n && n->path == to;
            };
            if (leads(t)) return t;
            const VaultNote* note = after.find(to);
            const std::string name = note ? after.linkName(*note) : "";
            return changed(!path && !name.empty() && leads(name) ? name : withoutMd(to));
        };
    };
    for (const VaultNote& n : vault.notes()) {
        // What the index holds can be a few seconds old: a note written since is read again.
        const std::string file = vault.absolutePath(n.path);
        const auto text = fileStamp(file) == n.stamp ? vault.text(n.path) : readFile(file);
        if (!text) continue;
        int count = 0;
        std::string fresh = editNoteLinks(*text, editFor(n.path, count));
        if (count > 0) fresh = renameRouteStops(*text, fresh);
        fresh = moveMarkdownLinks(fresh, n.path, now(n.path), moved, &count);
        if (n.title == "Campaign" && n.folder.size() >= 11 &&
            n.folder.compare(n.folder.size() - 11, 11, "DnD Toolbox") == 0) {
            Note campaign = Note::parse(fresh);
            auto pins = parsePins(campaign.get(kSessionPinsKey, ""));
            int pinned = 0;
            for (auto& pin : pins)
                if (pin.kind == "note" && moved.count(pin.value)) pin.value = now(pin.value), ++pinned;
            if (pinned > 0) {
                campaign.set(kSessionPinsKey, serializePins(pins));
                fresh = campaign.serialize();
                count += pinned;
            }
            const std::string handouts = n.folder + "/Handouts.json";
            auto shown = handoutsFromJson(readFile(vault.absolutePath(handouts)).value_or(""));
            int followed = 0;
            for (Handout& h : shown)
                if (moved.count(h.note)) h.note = now(h.note), ++followed;
            if (followed > 0) out.contents[handouts] = handoutsToJson(shown);
            out.links += followed;
            // The characters' own notes, by their title.
            std::error_code ec;
            for (const auto& f : std::filesystem::directory_iterator(
                     std::filesystem::u8path(vault.absolutePath(n.folder + "/Characters")), ec)) {
                if (f.path().extension() != ".json") continue;
                auto who = nlohmann::ordered_json::parse(readFile(f.path().u8string()).value_or(""), nullptr, false);
                if (!who.is_object() || !who.contains("pcNote") || !who["pcNote"].is_string()) continue;
                const VaultNote* own = vault.resolve(who["pcNote"].get<std::string>(), n.path);
                if (!own || !moved.count(own->path)) continue;
                const std::string title = withoutMd(fileName(now(own->path)));
                if (title == own->title) continue;
                who["pcNote"] = title;
                out.contents[n.folder + "/Characters/" + f.path().filename().u8string()] = who.dump(2) + "\n";
                ++out.links;
            }
        }
        if (count == 0) continue;
        out.contents[n.path] = std::move(fresh);
        out.links += count;
    }
    for (const VaultMapFile& m : vault.mapFiles()) {
        int count = 0;
        const auto edit = editFor(m.path, count);
        const std::string file = vault.absolutePath(m.path);
        for (const FileLink& link : m.links) edit(link);
        if (count == 0 && fileStamp(file) == m.stamp) continue; // most of them: no need to read the painted data
        const auto bytes = readFile(file);
        if (!bytes) continue;
        count = 0;
        std::string fresh = editWorldMapLinks(*bytes, edit);
        if (count == 0) continue;
        out.contents[m.path] = std::move(fresh);
        out.links += count;
    }
    return out;
}

} // namespace dnd
