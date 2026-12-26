#include "core/note_links.h"

#include "core/storage.h"
#include "core/text.h"

#include <algorithm>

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
            if (link.kind == LinkKind::NotePath) return changed(now(t));
            if (link.kind == LinkKind::Beside) { // it can only name what is in its folder
                const auto slash = oldPath.rfind('/');
                const std::string was = slash == std::string::npos ? t : oldPath.substr(0, slash + 1) + t;
                return changed(fileName(now(was)));
            }
            if (link.kind == LinkKind::File || link.kind == LinkKind::OwnFile) {
                std::string was = vault.resolveAttachment(t, oldPath);
                for (const auto& m : vault.mapFiles())
                    if (was.empty() && equalsIgnoreCase(m.path, t)) was = m.path;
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
        const auto text = vault.text(n.path);
        if (!text) continue;
        int count = 0;
        std::string fresh = editNoteLinks(*text, editFor(n.path, count));
        fresh = moveMarkdownLinks(fresh, n.path, now(n.path), moved, &count);
        if (count == 0) continue;
        out.contents[n.path] = std::move(fresh);
        out.links += count;
    }
    for (const VaultMapFile& m : vault.mapFiles()) {
        int count = 0;
        const auto edit = editFor(m.path, count);
        for (const FileLink& link : m.links) edit(link);
        if (count == 0) continue; // most of them: no need to read the painted data
        const auto bytes = readFile(vault.absolutePath(m.path));
        if (!bytes) continue;
        out.contents[m.path] = editWorldMapLinks(*bytes, edit);
        out.links += count / 2;
    }
    return out;
}

} // namespace dnd
