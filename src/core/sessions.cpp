#include "core/sessions.h"

#include "core/note.h"
#include "core/statblock.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <map>
#include <sstream>

namespace dnd {

// Text for a new session note. `previousTitle` empty -> "N/A".
static std::string newSessionNoteText(const std::string& date, const std::string& group, int number,
                                      const std::string& previousTitle);

namespace {
bool inTemplates(const VaultNote& n) { return n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0; }

bool isSession(const VaultNote& n) {
    return !inTemplates(n) && // templates carry the tag too
           std::any_of(n.tags.begin(), n.tags.end(),
                       [](const std::string& t) { return equalsIgnoreCase(t, kSessionTag); });
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string line;
    std::istringstream in(text);
    while (std::getline(in, line)) lines.push_back(line); // keep any '\r'
    return lines;
}
} // namespace

std::vector<SessionNote> listSessions(const VaultIndex& vault, const std::string& group) {
    std::vector<SessionNote> sessions;
    for (const auto& n : vault.notes()) {
        if (!isSession(n)) continue;
        const auto text = vault.text(n.path);
        if (!text) continue;
        const Note note = Note::parse(*text);
        std::string date = note.get("date", n.title);
        if (date.find("{{") != std::string::npos || date.find("<%") != std::string::npos)
            date = n.title; // unrendered template
        SessionNote s{n.path, n.title, date, note.get("group", ""), note.getInt("session", 0)};
        if (!group.empty() && !equalsIgnoreCase(s.group, group)) continue;
        sessions.push_back(std::move(s));
    }
    std::sort(sessions.begin(), sessions.end(), [](const SessionNote& a, const SessionNote& b) {
        if (a.number != b.number) return a.number < b.number;
        return a.date < b.date;
    });
    return sessions;
}

std::string guessSessionGroup(const VaultIndex& vault) {
    std::map<std::string, int> counts;
    for (const auto& s : listSessions(vault, ""))
        if (!s.group.empty()) ++counts[s.group];
    std::string best;
    int bestCount = 0;
    for (const auto& [group, count] : counts)
        if (count > bestCount) best = group, bestCount = count;
    return best;
}

std::string sessionFolder(const VaultIndex& vault) {
    std::map<std::string, int> counts;
    for (const auto& n : vault.notes())
        if (isSession(n)) ++counts[n.folder];
    std::string best = "Session notes";
    int bestCount = 0;
    for (const auto& [folder, count] : counts)
        if (count > bestCount) best = folder, bestCount = count;
    return best;
}

std::string sessionFolderFor(const VaultIndex& vault, const std::string& campaignFolder) {
    if (campaignFolder.empty()) return sessionFolder(vault);
    const std::string prefix = campaignFolder + "/";
    std::map<std::string, int> counts;
    for (const auto& n : vault.notes())
        if (isSession(n) && (n.folder == campaignFolder || n.folder.rfind(prefix, 0) == 0)) ++counts[n.folder];
    std::string best = prefix + "Sessions";
    int bestCount = 0;
    for (const auto& [folder, count] : counts)
        if (count > bestCount) best = folder, bestCount = count;
    return best;
}

std::string newSessionNoteText(const std::string& date, const std::string& group, int number,
                               const std::string& previousTitle) {
    std::string text = "---\n";
    text += "date: " + date + "\n";
    text += "group: " + yamlScalar(group) + "\n";
    text += "session: " + std::to_string(number) + "\n";
    text += "tags:\n  - " + std::string(kSessionTag) + "\n";
    text += "---\n\n";
    text += "> [!abstract] Navigation\n";
    text += "> **Previous:** " + (previousTitle.empty() ? std::string("N/A") : "[[" + previousTitle + "]]") + "\n";
    text += "> **Next:** N/A\n\n";
    text += "## Live Notes\n\n";
    return text;
}

std::optional<std::string> vaultTemplate(const VaultIndex& vault, const std::string& type) {
    const std::string name = "Template, " + type;
    for (const auto& n : vault.notes())
        if (inTemplates(n) && equalsIgnoreCase(n.title, name))
            if (auto text = vault.text(n.path)) return text;
    return std::nullopt;
}

std::string sessionNoteFromTemplate(const std::string& templateText, const std::string& date, const std::string& group,
                                    int number, const std::string& previousTitle) {
    Note note = Note::parse(applyTemplate(templateText, date, date));
    note.set("date", date);
    note.set("group", group);
    note.set("session", std::to_string(number));
    auto tags = note.getList("tags");
    if (std::none_of(tags.begin(), tags.end(), [](const std::string& t) { return equalsIgnoreCase(t, kSessionTag); }))
        tags.emplace_back(kSessionTag);
    note.setList("tags", tags);
    const std::string previous = previousTitle.empty() ? "N/A" : "[[" + previousTitle + "]]";
    std::vector<std::string> lines = splitLines(note.body);
    bool found = false;
    for (auto& line : lines) {
        const auto pos = line.find("**Previous:**");
        if (pos == std::string::npos) continue;
        line.erase(pos);
        line.append("**Previous:** ").append(previous);
        found = true;
        break;
    }
    std::string body;
    if (!found) body = "\n> [!abstract] Navigation\n> **Previous:** " + previous + "\n> **Next:** N/A\n";
    for (const auto& l : lines) body += l + "\n";
    note.body = body;
    return note.serialize();
}

std::string setNextLink(const std::string& noteText, const std::string& nextTitle) {
    std::vector<std::string> lines = splitLines(noteText);
    bool changed = false;
    for (auto& line : lines) {
        const auto pos = line.find("**Next:**");
        if (pos == std::string::npos) continue;
        const bool cr = !line.empty() && line.back() == '\r';
        std::string replaced = line.substr(0, pos);
        replaced += "**Next:** [[";
        replaced += nextTitle;
        replaced += "]]";
        if (cr) replaced += '\r';
        line = std::move(replaced);
        changed = true;
        break;
    }
    if (!changed) return noteText;
    std::string out;
    for (const auto& line : lines) out += line + "\n";
    if (!noteText.empty() && noteText.back() != '\n') out.pop_back();
    return out;
}

std::string appendToToolboxSection(const std::string& noteText, const std::string& title,
                                   const std::vector<std::string>& lines) {
    std::string block;
    if (!title.empty()) block += "### " + title + "\n\n";
    for (const auto& l : lines) block += l + "\n";

    std::vector<std::string> all = splitLines(noteText);
    int heading = -1;
    for (int i = 0; i < static_cast<int>(all.size()); ++i)
        if (trim(all[static_cast<std::size_t>(i)]) == kToolboxHeading) heading = i;
    if (heading < 0) {
        std::string out = noteText;
        if (!out.empty() && out.back() != '\n') out += '\n';
        if (!out.empty()) out += '\n';
        return out + kToolboxHeading + "\n\n" + block;
    }
    // Insert at the end of the section: before the next "## " heading, or at the end.
    std::size_t insertAt = all.size();
    for (std::size_t i = static_cast<std::size_t>(heading) + 1; i < all.size(); ++i)
        if (all[i].rfind("## ", 0) == 0) {
            insertAt = i;
            break;
        }
    while (insertAt > static_cast<std::size_t>(heading) + 1 && trim(all[insertAt - 1]).empty()) --insertAt;
    std::string out;
    for (std::size_t i = 0; i < insertAt; ++i) out += all[i] + "\n";
    out += "\n" + block;
    if (insertAt < all.size() && !trim(all[insertAt]).empty()) out += "\n";
    for (std::size_t i = insertAt; i < all.size(); ++i) out += all[i] + "\n";
    return out;
}

std::optional<CreatedSession> createSessionNote(const VaultIndex& vault, const std::string& date,
                                                const std::string& group, std::string* error,
                                                const std::string& folderOverride) {
    const auto sessions = listSessions(vault, group);
    const std::string folder = folderOverride.empty() ? sessionFolder(vault) : folderOverride;
    const std::string rel = (folder.empty() ? "" : folder + "/") + date + ".md";
    if (vault.find(rel) || fileStamp(vault.absolutePath(rel)).exists) {
        if (error) *error = "a note for " + date + " already exists";
        return std::nullopt;
    }
    const SessionNote* previous = sessions.empty() ? nullptr : &sessions.back();
    const int number = previous ? previous->number + 1 : 1;
    CreatedSession created;
    created.note = {rel, date, date, group, number};
    const std::string previousTitle = previous ? previous->title : "";
    const auto tpl = vaultTemplate(vault, "Session");
    if (!writeFileAtomic(vault.absolutePath(rel),
                         tpl ? sessionNoteFromTemplate(*tpl, date, group, number, previousTitle)
                             : newSessionNoteText(date, group, number, previousTitle),
                         error))
        return std::nullopt;
    if (previous) {
        const std::string prevPath = vault.absolutePath(previous->path);
        if (const auto text = readFile(prevPath)) {
            const std::string updated = setNextLink(*text, date);
            if (updated != *text) created.updatedPrevious = writeFileAtomic(prevPath, updated, nullptr);
        }
    }
    return created;
}

} // namespace dnd
