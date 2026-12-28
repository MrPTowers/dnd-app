#include "core/vault_template.h"

#include "core/ambience.h"
#include "core/calendar.h"
#include "core/campaign.h"
#include "core/note_templates.h"
#include "core/reorganize.h" // editDistance, isProtectedFolder
#include "core/statblock.h"  // improveCharacterTemplate
#include "core/storage.h"
#include "core/tag_index.h"
#include "core/text.h"
#include "core/vault.h"
#include "core/world_homebrew.h"
#include "core/worlds.h"
#include "core/zip_file.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <map>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace dnd {

namespace {

constexpr std::size_t kMostFiles = 2000, kMostFolders = 2000;
constexpr std::uint32_t kLargestFile = 8U << 20;
constexpr const char* kManifest = "template.json";
constexpr const char* kWorldMark = "<World>"; // the world's folder in settings; no real folder can have this name
const char* const kCalendarFile = "Calendar.md";
const char* const kHomebrewFile = "Homebrew.json";
const char* const kMusicFile = "Music.md";

struct PartName {
    VaultPart part;
    const char *id, *label;
};
constexpr PartName kPartNames[kVaultParts] = {
    {VaultPart::NoteTemplates, "note-templates", "Note templates"},
    {VaultPart::Tags, "tags", "Tags.md and its meanings"},
    {VaultPart::Settings, "settings", "Look and basic settings"},
    {VaultPart::PluginSettings, "plugin-settings", "Plugin settings"},
    {VaultPart::Calendar, "calendar", "Calendar"},
    {VaultPart::Homebrew, "homebrew", "World homebrew"},
    {VaultPart::Music, "music", "Music and ambience notes"},
};

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

std::vector<std::string> split(const std::string& path) {
    std::vector<std::string> out(1);
    for (const char c : path) {
        if (c == '/')
            out.emplace_back();
        else
            out.back() += c;
    }
    return out;
}

// A relative path that stays inside the folder it's put in, on every system.
bool safePath(const std::string& path) {
    if (path.empty() || path.size() > 400) return false;
    for (const char c : path)
        if (std::string("\\:*?\"<>|").find(c) != std::string::npos || static_cast<unsigned char>(c) < 32) return false;
    for (const auto& part : split(path)) {
        if (part.empty() || part.back() == '.' || part.back() == ' ') return false; // "." and ".." too
        const std::string stem = toLower(part.substr(0, part.find('.')));
        for (const char* reserved : {"con", "prn", "aux", "nul"})
            if (stem == reserved) return false;
        if (stem.size() == 4 && (stem.rfind("com", 0) == 0 || stem.rfind("lpt", 0) == 0) && stem[3] >= '0' &&
            stem[3] <= '9')
            return false;
    }
    return true;
}

bool hasEnding(const std::string& s, const std::string& end) {
    return s.size() >= end.size() && equalsIgnoreCase(s.substr(s.size() - end.size()), end);
}

// Whether a template can have this file. Obsidian's workspace, sync and account files and the plugins themselves can't
// come in by any part.
bool allowed(VaultPart part, const std::string& path) {
    if (!safePath(path)) return false;
    const auto p = split(path);
    switch (part) {
    case VaultPart::NoteTemplates: return p.size() > 1 && p[0] == "Templates" && hasEnding(path, ".md");
    case VaultPart::Tags: return path == kTagIndexPath;
    case VaultPart::Settings:
        if (p[0] != ".obsidian") return false;
        if (p.size() == 2)
            for (const char* name : {"app.json", "appearance.json", "hotkeys.json", "core-plugins.json", "types.json",
                                     "templates.json", "daily-notes.json"})
                if (p[1] == name) return true;
        if (p.size() == 3 && p[1] == "snippets") return hasEnding(p[2], ".css");
        return p.size() == 4 && p[1] == "themes" && (p[3] == "theme.css" || p[3] == "manifest.json");
    case VaultPart::PluginSettings:
        return p.size() == 4 && p[0] == ".obsidian" && p[1] == "plugins" && p[3] == "data.json";
    case VaultPart::Calendar: return path == kCalendarFile;
    case VaultPart::Homebrew: return path == kHomebrewFile;
    case VaultPart::Music: return path == kMusicFile || path == std::string(kAmbiencePresetsNote) + ".md";
    }
    return false;
}

bool allowedFolder(const std::string& path) {
    if (!safePath(path)) return false;
    for (const auto& part : split(path))
        if (part[0] == '.' || equalsIgnoreCase(part, "DnD Toolbox")) return false;
    return true;
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
    for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
        text.replace(at, from.size(), to);
    return text;
}
// A name as it stands inside a JSON string.
std::string inJson(const std::string& name) {
    const std::string quoted = json(name).dump();
    return quoted.substr(1, quoted.size() - 2);
}

std::string calendarText(const std::string& title, const Calendar& c) {
    std::string out = "---\ntags:\n  - lore\n---\n# " + title + "\n";
    if (!c.seasons.empty()) {
        out += "\n## Seasons\n";
        for (std::size_t i = 0; i < c.seasons.size(); ++i) out += std::to_string(i + 1) + ". " + c.seasons[i] + "\n";
    }
    out += "\n## Months\n" + std::to_string(c.months.front().days) + " days each\n1. Month\n\n## Days\n" +
           std::to_string(c.weekdays.size()) + " day weeks\n";
    out = calendarNoteWithMonths(out, c);
    return c.weekdays.empty() ? out : calendarNoteWithWeekdays(out, c.weekdays);
}

const char* const kPlaceTags[] = {"landmass", "region",   "nation",         "settlement", "city",
                                  "town",     "village",  "place",          "location",   "landmark",
                                  "district", "building", "natural-feature"};

// Unticks folders named after the vault's places: "Characters/NPCs/Tegenmar" beside a Tegenmar note tagged #region.
void untickPlaces(std::vector<TemplateFolder>& folders, const VaultIndex& vault) {
    std::vector<std::string> places;
    for (const auto& n : vault.notes())
        if (std::any_of(n.tags.begin(), n.tags.end(), [](const std::string& t) {
                return std::any_of(std::begin(kPlaceTags), std::end(kPlaceTags),
                                   [&t](const char* tag) { return equalsIgnoreCase(t, tag); });
            }))
            places.push_back(toLower(n.title));
    std::map<std::pair<bool, std::string>, std::pair<int, int>> siblings; // folder above -> places in it, all in it
    const auto parent = [](const TemplateFolder& f) {
        const auto slash = f.path.rfind('/');
        return std::make_pair(f.inWorld, slash == std::string::npos ? std::string() : f.path.substr(0, slash));
    };
    for (auto& f : folders) {
        const std::string name = toLower(split(f.path).back());
        f.ticked = std::none_of(places.begin(), places.end(), [&name](const std::string& p) {
            return p == name || (name.size() >= 6 && p.size() >= 6 && editDistance(p, name) <= 1);
        });
        auto& s = siblings[parent(f)];
        s.first += f.ticked ? 0 : 1;
        ++s.second;
    }
    // Where half the folders are places, the rest are too; and so is what's inside one.
    for (auto& f : folders) {
        const auto above = parent(f);
        if (const auto& s = siblings[above]; !above.second.empty() && s.first * 2 >= s.second && s.first > 0)
            f.ticked = false;
        for (const auto& o : folders)
            if (!o.ticked && o.inWorld == f.inWorld && f.path.rfind(o.path + "/", 0) == 0) f.ticked = false;
    }
}

std::string recommendedPlugins() {
    return "---\ntags:\n  - utility\n---\n# Recommended plugins\n\n"
           "DnD Toolbox works without any of these. In Obsidian, open Settings > Community plugins > Browse, and "
           "install the ones you want.\n\n"
           "- **Templater**: fills in the title and date of the note templates when you make a note in Obsidian. Set "
           "its template folder to `Templates`.\n"
           "- **Fantasy Statblocks**: shows the monster stat blocks the app saves.\n"
           "- **Leaflet**: maps with markers inside notes. The app's Maps page shows them too.\n"
           "- **Dataview**: lists and tables made from the properties of your notes.\n";
}

} // namespace

const char* vaultPartLabel(VaultPart part) {
    for (const auto& p : kPartNames)
        if (p.part == part) return p.label;
    return "";
}

bool VaultTemplate::has(VaultPart part) const {
    return std::any_of(files.begin(), files.end(), [part](const TemplateFile& f) { return f.part == part; });
}

std::set<VaultPart> VaultTemplate::parts() const {
    std::set<VaultPart> out;
    for (const auto& f : files) out.insert(f.part);
    return out;
}

VaultTemplate VaultTemplate::only(const std::set<VaultPart>& keep) const {
    VaultTemplate out;
    out.name = name;
    out.worldFolders = worldFolders;
    for (const auto& f : folders)
        if (f.ticked) out.folders.push_back(f);
    for (const auto& f : files)
        if (keep.count(f.part)) out.files.push_back(f);
    return out;
}

VaultTemplate starterTemplate() {
    VaultTemplate t;
    t.name = "Built-in starter";
    VaultTags tags;
    const auto add = [&](const std::string& type, const std::string& tag, const std::string& text) {
        t.files.push_back({VaultPart::NoteTemplates, "Templates/Template, " + type + ".md", text});
        tags.counts[toLower(tag)] = 0;
        tags.spelling[toLower(tag)] = tag;
        tags.templates[toLower(tag)] = "Template, " + type;
    };
    for (const auto& type : noteTemplateTypes()) add(type.type, type.tags.front(), improveNoteTemplate(type, ""));
    add("NPC", "npc",
        improveCharacterTemplate("---\ntags:\n  - npc\n---\n## Appearance\n\n## Personality\n\n## Goals\n\n"
                                 "## Relationships\n\n## Secrets\n",
                                 false));
    add("PC", "pc",
        improveCharacterTemplate("---\ntags:\n  - pc\n---\n## Appearance\n\n## Backstory\n\n## Bonds\n\n## Goals\n",
                                 true));
    for (const char* tag : {"lore", "utility"}) { // the calendar's and the plugin note's
        tags.counts[tag] = 0;
        tags.spelling[tag] = tag;
    }
    t.files.push_back({VaultPart::Tags, kTagIndexPath, tagIndexText("", tags, true)});
    t.files.push_back({VaultPart::Settings, ".obsidian/templates.json", "{\n  \"folder\": \"Templates\"\n}\n"});
    return t;
}

std::optional<VaultTemplate> templateFromVault(const std::string& vaultRoot, const std::string& world,
                                               std::string* error) {
    if (!isObsidianVault(vaultRoot)) return fail(error, "That folder isn't an Obsidian vault"), std::nullopt;
    VaultIndex vault;
    if (!vault.open(vaultRoot)) return fail(error, "The vault can't be read"), std::nullopt;
    const fs::path root = fs::u8path(vaultRoot);
    std::vector<std::string> campaignsFolders;
    findCampaignFolders(vaultRoot, &campaignsFolders);
    const WorldScope scope{world, worldsOf(campaignsFolders)};

    VaultTemplate t;
    t.name = root.filename().u8string();
    t.worldFolders = !world.empty();
    std::error_code ec;
    const auto take = [&](VaultPart part, const std::string& path, const fs::path& from) {
        if (!allowed(part, path) || t.files.size() >= kMostFiles || !fs::is_regular_file(from, ec) ||
            fs::file_size(from, ec) > kLargestFile)
            return;
        if (auto data = readFile(from.u8string())) t.files.push_back({part, path, std::move(*data)});
    };

    // Folders, and the note templates.
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; it != end; it.increment(ec)) {
        if (ec) break;
        const std::string path = it->path().lexically_relative(root).generic_u8string();
        if (!it->is_directory(ec)) {
            if (path.rfind("Templates/", 0) == 0) take(VaultPart::NoteTemplates, path, it->path());
            continue;
        }
        if (path == "Templates" || path.rfind("Templates/", 0) == 0) continue;
        // Campaigns, the app's data, hidden folders and other worlds stay out.
        if (!allowedFolder(path) || !scope.has(path) || it->path().filename() == "Campaigns") {
            it.disable_recursion_pending();
            continue;
        }
        if (path == world || t.folders.size() >= kMostFolders) continue;
        const bool inWorld = !world.empty() && path.rfind(world + "/", 0) == 0;
        if (!inWorld && !world.empty() && world.rfind(path + "/", 0) == 0) continue; // a folder the world is in
        t.folders.push_back({inWorld ? path.substr(world.size() + 1) : path, inWorld, true});
    }
    std::sort(t.folders.begin(), t.folders.end(), [](const TemplateFolder& a, const TemplateFolder& b) {
        return a.inWorld != b.inWorld ? !a.inWorld : a.path < b.path;
    });
    untickPlaces(t.folders, vault);

    if (const auto text = vault.text(kTagIndexPath))
        t.files.push_back({VaultPart::Tags, kTagIndexPath, tagIndexText(*text, VaultTags{}, false)});

    // Obsidian's files, the ones a template can have. The world's folder in them gets the new world's name later.
    fs::recursive_directory_iterator settings(root / ".obsidian", fs::directory_options::skip_permission_denied, ec);
    for (; !ec && settings != end; settings.increment(ec)) {
        if (settings->is_directory(ec)) continue;
        const std::string path = settings->path().lexically_relative(root).generic_u8string();
        for (const VaultPart part : {VaultPart::Settings, VaultPart::PluginSettings})
            take(part, path, settings->path());
    }
    if (!world.empty())
        for (auto& f : t.files)
            if ((f.part == VaultPart::Settings || f.part == VaultPart::PluginSettings) && hasEnding(f.path, ".json"))
                f.data = replaced(f.data, "\"" + inJson(world) + "/", std::string("\"") + kWorldMark + "/");

    if (const VaultNote* note = worldCalendarNote(vault, scope))
        if (const auto text = vault.text(note->path))
            t.files.push_back({VaultPart::Calendar, kCalendarFile, calendarText("Calendar", parseCalendarNote(*text))});
    take(VaultPart::Homebrew, kHomebrewFile, root / fs::u8path(worldHomebrewPath(world)));
    for (const std::string title : {"Music", kAmbiencePresetsNote})
        if (const VaultNote* note = worldNoteCalled(vault, scope, title))
            take(VaultPart::Music, title + ".md", root / fs::u8path(note->path));
    return t;
}

bool saveVaultTemplate(const std::string& path, const VaultTemplate& t, std::string* error) {
    json manifest = {{"dnd-toolbox-vault-template", 1}, {"name", t.name}, {"worldFolders", t.worldFolders}};
    manifest["folders"] = json::array();
    for (const auto& f : t.folders)
        manifest["folders"].push_back({{"path", f.path}, {"inWorld", f.inWorld}, {"ticked", f.ticked}});
    ZipWriter zip(path);
    zip.add(kManifest, manifest.dump(2, ' ', false, json::error_handler_t::replace));
    for (const auto& f : t.files)
        for (const auto& p : kPartNames)
            if (p.part == f.part) zip.add(std::string(p.id) + "/" + f.path, f.data);
    return zip.finish() || fail(error, zip.error());
}

std::optional<VaultTemplate> loadVaultTemplate(const std::string& path, std::string* error) {
    const auto zip = ZipReader::open(path, error);
    if (!zip) return std::nullopt;
    const auto no = [&](const char* why) {
        fail(error, why);
        return std::nullopt;
    };
    const auto* entry = zip->find(kManifest);
    const auto text = entry && entry->size <= kLargestFile ? zip->read(*entry) : std::nullopt;
    const json manifest = text ? json::parse(*text, nullptr, false) : json();
    if (!manifest.is_object() || !manifest.contains("dnd-toolbox-vault-template"))
        return no("That isn't a vault template.");
    const json& version = manifest["dnd-toolbox-vault-template"];
    if (!version.is_number_integer() || version.get<long long>() > 1)
        return no("That template is from a newer version of the app.");
    VaultTemplate t;
    if (manifest.contains("name") && manifest["name"].is_string()) t.name = manifest["name"].get<std::string>();
    t.worldFolders = manifest.contains("worldFolders") && manifest["worldFolders"].is_boolean() &&
                     manifest["worldFolders"].get<bool>();
    if (manifest.contains("folders") && manifest["folders"].is_array())
        for (const auto& f : manifest["folders"]) {
            if (!f.is_object() || !f.contains("path") || !f["path"].is_string() || t.folders.size() >= kMostFolders)
                continue;
            const auto flag = [&f](const char* key, bool otherwise) {
                return f.contains(key) && f[key].is_boolean() ? f[key].get<bool>() : otherwise;
            };
            TemplateFolder folder{f["path"].get<std::string>(), flag("inWorld", false), flag("ticked", true)};
            if (allowedFolder(folder.path)) t.folders.push_back(std::move(folder));
        }
    for (const auto& e : zip->entries()) {
        const auto slash = e.name.find('/');
        if (slash == std::string::npos || t.files.size() >= kMostFiles) continue;
        for (const auto& p : kPartNames) {
            const std::string inside = e.name.substr(slash + 1);
            if (e.name.compare(0, slash, p.id) != 0 || !allowed(p.part, inside) || e.size > kLargestFile) continue;
            auto data = zip->read(e);
            if (!data) return no("The template is damaged.");
            t.files.push_back({p.part, inside, std::move(*data)});
        }
    }
    return t;
}

std::string vaultAround(const std::string& folder) {
    std::error_code ec;
    fs::path at = fs::absolute(fs::u8path(folder), ec).lexically_normal();
    if (!at.has_filename()) at = at.parent_path();
    for (;; at = at.parent_path()) {
        if (isObsidianVault(at.u8string())) return at.u8string();
        if (at == at.parent_path() || at.empty()) return "";
    }
}

bool createVault(const NewVault& spec, std::string* error) {
    const std::string folder = trim(spec.folder);
    if (folder.empty()) return fail(error, "Choose a folder");
    if (!fs::u8path(folder).is_absolute()) return fail(error, "That isn't a full path to a folder");
    if (const std::string vault = vaultAround(folder); !vault.empty())
        return fail(error, "That folder is in a vault already: " + vault);
    std::string why;
    if (!validWorldName(spec.world.name, &why)) return fail(error, why);
    const fs::path root = fs::u8path(folder);
    std::error_code ec;
    if (fs::exists(root / fs::u8path(spec.world.name), ec))
        return fail(error, "There's already a folder called \"" + spec.world.name + "\" in it");
    for (const auto& f : spec.from.files)
        if (f.part == VaultPart::Homebrew && spec.parts.count(f.part) &&
            WorldHomebrew::fresh(spec.world.name).import(f.data, nullptr) < 0)
            return fail(error, "The template's homebrew can't be read; untick it to go on");
    fs::create_directories(root, ec);
    if (!fs::is_directory(root, ec)) return fail(error, "Couldn't make " + folder);

    const VaultTemplate from = spec.from.only(spec.parts);
    NewWorld world = spec.world;
    if (from.worldFolders) {
        world.folders.emplace();
        for (const auto& f : from.folders)
            if (f.inWorld) world.folders->push_back(f.path);
    }
    for (const auto& f : from.files) {
        if (f.part == VaultPart::Homebrew) world.homebrew = f.data;
        if (f.part != VaultPart::Calendar) continue;
        if (const Calendar c = parseCalendarNote(f.data); c.valid())
            world.calendarNote = calendarText(world.name + " Calendar", c);
    }
    // Only what's missing: a folder that had files keeps every one of them as it is.
    const auto put = [&](const std::string& rel, const std::string& data) {
        const fs::path to = root / fs::u8path(rel);
        if (fs::exists(to, ec)) return true;
        fs::create_directories(to.parent_path(), ec);
        return writeFileAtomic(to.u8string(), data, error);
    };
    for (const auto& f : from.folders) {
        if (f.inWorld) continue;
        fs::create_directories(root / fs::u8path(f.path), ec);
        if (ec) return fail(error, "Couldn't make " + f.path + ": " + ec.message());
    }
    for (const auto& f : from.files)
        if (f.part == VaultPart::NoteTemplates || f.part == VaultPart::Tags)
            if (!put(f.path, f.data)) return false;
    if (!put("Recommended Plugins.md", recommendedPlugins())) return false;
    if (!createWorld(folder, world, error)) return false;
    for (const auto& f : from.files)
        if (f.part == VaultPart::Music && !put(world.name + "/" + f.path, f.data)) return false;
    // Obsidian's folder comes last: until then this isn't a vault, and a problem before it doesn't leave half of one.
    for (const auto& f : from.files)
        if (f.part == VaultPart::Settings || f.part == VaultPart::PluginSettings)
            if (!put(f.path, replaced(f.data, std::string("\"") + kWorldMark + "/", "\"" + inJson(world.name) + "/")))
                return false;
    return put(".obsidian/app.json", "{}\n");
}

} // namespace dnd
