#include "core/campaign_bundle.h"

#include "core/ambience.h"
#include "core/campaign.h"
#include "core/link_text.h"
#include "core/rng.h"
#include "core/text.h"
#include "core/world_homebrew.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <deque>
#include <filesystem>
#include <functional>
#include <set>
#include <unordered_map>

namespace fs = std::filesystem;
using nlohmann::json;

namespace dnd {

namespace {

constexpr const char* kManifest = "DnD Toolbox export.json";
constexpr const char* kVault = "Vault/";
constexpr const char* kApp = "App/";
constexpr const char* kInVault = "vault://";
constexpr int kFormat = 1;

std::string lowerExtension(const std::string& path) { return toLower(fs::u8path(path).extension().u8string()); }

bool isPicture(const std::string& path) {
    const std::string ext = lowerExtension(path);
    for (const char* e : {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".svg", ".pdf"})
        if (ext == e) return true;
    return false;
}
bool isText(const std::string& path) {
    const std::string ext = lowerExtension(path);
    return ext == ".md" || ext == ".json" || ext == ".worldmap" || ext == ".canvas";
}
bool under(const std::string& path, const std::string& folder) {
    return folder.empty() || startsWith(path, folder + "/");
}
bool hidden(const std::string& path) { return path.rfind('.', 0) == 0 || path.find("/.") != std::string::npos; }

std::string slashes(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

bool isFullPath(const std::string& s) {
    return s.size() > 3 && s.size() < 1000 && s.find('\n') == std::string::npos &&
           (s[0] == '/' || s[0] == '\\' || (s[1] == ':' && (s[2] == '\\' || s[2] == '/')));
}

void eachString(json& j, const std::function<void(const std::string& key, std::string& text)>& visit,
                const std::string& key = "") {
    if (j.is_string())
        visit(key, j.get_ref<std::string&>());
    else if (j.is_object())
        for (auto& [k, v] : j.items()) eachString(v, visit, k);
    else if (j.is_array())
        for (auto& v : j) eachString(v, visit, key);
}

// A JSON file's text with changed strings, otherwise as it was written (its spacing and order stay).
std::string withStrings(const std::string& text, const std::function<std::string(const std::string&)>& change) {
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded()) return text;
    std::map<std::string, std::string> changes;
    eachString(j, [&](const std::string&, std::string& s) {
        std::string now = change(s);
        if (now == s) return;
        changes[json(s).dump()] = json(now).dump();
        s = std::move(now);
    });
    if (changes.empty()) return text;
    std::string out = text;
    for (const auto& [from, to] : changes)
        for (std::size_t at = 0; (at = out.find(from, at)) != std::string::npos; at += to.size())
            out.replace(at, from.size(), to);
    return json::parse(out, nullptr, false) == j ? out : j.dump(2) + "\n";
}

// Without the players' links: whoever has one opens that player's page.
void dropTokens(json& j) {
    if (j.is_object()) j.erase("playerToken");
    if (j.is_structured())
        for (auto& v : j) dropTokens(v);
}

bool isCharacterFile(const std::string& path) {
    return path.find("DnD Toolbox/Characters/") != std::string::npos && lowerExtension(path) == ".json";
}

struct Planner {
    const VaultIndex& vault;
    const BundleWish& wish;
    BundlePlan plan;
    std::set<std::string> taken, leftOut;
    std::deque<std::string> toRead;
    std::unordered_map<std::string, std::string> pictures; // lower-case path, or a name only one has -> path

    Planner(const VaultIndex& v, const BundleWish& w) : vault(v), wish(w) {
        std::unordered_map<std::string, int> names;
        const auto nameOf = [](const std::string& p) { return toLower(p.substr(p.rfind('/') + 1)); };
        for (const auto& a : vault.attachments())
            if (isPicture(a)) ++names[nameOf(a)];
        for (const auto& a : vault.attachments()) {
            if (!isPicture(a)) continue;
            pictures[toLower(a)] = a;
            if (names[nameOf(a)] == 1) pictures.emplace(nameOf(a), a);
        }
    }

    bool inOther(const std::string& path) const {
        for (const auto& c : wish.campaigns)
            if (under(path, c)) return false;
        return std::any_of(wish.otherCampaigns.begin(), wish.otherCampaigns.end(),
                           [&](const std::string& c) { return !c.empty() && under(path, c); });
    }

    bool add(const std::string& path, BundlePart part) {
        if (path.empty() || hidden(path) || taken.count(path)) return false;
        if (inOther(path)) {
            leftOut.insert(path);
            return false;
        }
        const std::string source = vault.absolutePath(path);
        std::error_code ec;
        const auto size = fs::file_size(fs::u8path(source), ec);
        if (ec) return false;
        taken.insert(path);
        plan.files.push_back({path, source, part, size});
        if (isText(path)) toRead.push_back(path);
        // A made map's drawing goes with its picture.
        if (isPicture(path)) add(fs::u8path(path).replace_extension(".worldmap").generic_u8string(), part);
        return true;
    }

    void addFolder(const std::string& folder, BundlePart part) {
        std::error_code ec;
        const fs::path root = fs::u8path(vault.absolutePath(folder));
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            std::error_code one;
            if (it->path().filename().u8string().rfind('.', 0) == 0) {
                if (it->is_directory(one)) it.disable_recursion_pending();
            } else if (it->is_regular_file(one)) {
                std::string path = folder.empty() ? "" : folder + "/";
                path += it->path().lexically_relative(root).generic_u8string();
                add(path, part);
            }
        }
    }

    void addTarget(const std::string& target, const std::string& from) {
        if (target.empty()) return;
        if (const VaultNote* n = vault.resolve(target, from))
            add(n->path, BundlePart::World);
        else if (const std::string file = vault.resolveAttachment(target, from); !file.empty())
            add(file, BundlePart::Pictures);
    }

    // A link of a map: to a note, its pictures, the picture it traces over, another map or a battle map.
    void addLink(const FileLink& link, const std::string& from) {
        if (link.target.empty()) return;
        if (link.kind == LinkKind::Note) {
            if (const VaultNote* n = vault.follow(link, from))
                add(n->path, BundlePart::World);
            else
                addTarget(link.target, from);
            return;
        }
        std::string path = link.target;
        if (link.kind == LinkKind::Beside)
            path = (fs::u8path(from).parent_path() / fs::u8path(path)).generic_u8string();
        if (link.kind == LinkKind::File && !fileStamp(vault.absolutePath(path)).exists)
            addTarget(path, from);
        else
            add(path, isPicture(path) ? BundlePart::Pictures : BundlePart::World);
    }

    // Pictures named in a text any other way: ![](a.png), "map: Sagar/Maps/a.png", a map's stamps.
    void addPicturesIn(const std::string& text, const std::string& from) {
        const std::string low = toLower(text);
        for (std::size_t dot = low.find('.'); dot != std::string::npos; dot = low.find('.', dot + 1)) {
            std::size_t end = dot + 1;
            while (end < low.size() && end - dot < 6 && low[end] >= 'a' && low[end] <= 'z') ++end;
            if (!isPicture("x" + low.substr(dot, end - dot))) continue;
            std::string best;
            for (std::size_t n = 1; n <= dot && n < 250 && low[dot - n] != '\n'; ++n) {
                const std::size_t at = dot - n;
                std::string name = low.substr(at, end - at);
                for (std::size_t p = 0; (p = name.find("%20", p)) != std::string::npos;) name.replace(p, 3, " ");
                if (pictures.count(name)) best = name; // the longest one wins: a path over its file's name
            }
            if (!best.empty())
                add(pictures.at(best), BundlePart::Pictures);
            else { // a name several files have: the nearest one, as Obsidian picks
                std::size_t at = dot;
                while (at > 0 && low.find_first_of("/\"[]()|:\n", at - 1) != at - 1) --at;
                addTarget(trim(text.substr(at, end - at)), from);
            }
        }
    }

    void follow(const std::string& path) {
        const VaultNote* note = vault.find(path);
        const auto text = note ? vault.text(path) : readFile(vault.absolutePath(path));
        if (!text) return;
        if (lowerExtension(path) == ".worldmap") { // the rest of the file is the painting
            for (const auto& l : worldMapLinks(*text)) addLink(l, path);
            return;
        }
        if (note)
            for (const auto& l : note->links) addTarget(l.target, path);
        else if (json j = json::parse(*text, nullptr, false); !j.is_discarded())
            eachString(j, [&](const std::string& key, std::string& s) {
                if (key == "pcNote" || key == "note" || endsWith(s, ".md")) addTarget(s, path);
                for (const auto& l : parseWikiLinks(s)) addTarget(l.target, path);
                if (!isFullPath(s) || !isPicture(s)) return;
                if (const std::string rel = placeInVault(s, vault.root()); !rel.empty())
                    add(rel, BundlePart::Pictures);
                else
                    addOutside(s, path);
            });
        // Places, regions and buildings on maps, by their notes' IDs where they have one.
        if (note)
            for (const auto& l : noteBlockLinks(*text)) addLink(l, path);
        addPicturesIn(*text, path);
    }

    // A picture the app uses from elsewhere on this computer: it comes along, beside the campaign's data.
    void addOutside(const std::string& full, const std::string& usedBy) {
        std::error_code ec;
        const fs::path source = fs::u8path(full);
        if (plan.outside.count(full) || !fs::is_regular_file(source, ec)) return;
        const std::string mark = "DnD Toolbox/";
        const auto data = usedBy.find(mark);
        const std::string folder =
            (data == std::string::npos ? wish.campaigns.front() + "/" + mark : usedBy.substr(0, data + mark.size())) +
            "Pictures/";
        const std::string stem = source.stem().u8string(), ext = source.extension().u8string();
        const std::string start = folder + stem;
        std::string path = start + ext;
        for (int n = 2; taken.count(path) || fs::exists(fs::u8path(vault.absolutePath(path)), ec); ++n)
            path = std::string(start).append(" ").append(std::to_string(n)).append(ext);
        const auto size = fs::file_size(source, ec);
        if (ec) return;
        taken.insert(path);
        plan.outside[full] = path;
        plan.files.push_back({path, full, BundlePart::Pictures, size});
    }

    void run() {
        for (const auto& c : wish.campaigns) addFolder(c, BundlePart::Campaign);
        std::set<std::string> worlds;
        for (const auto& c : wish.campaigns)
            if (std::string w; worldFolderOfCampaign(c, w)) worlds.insert(w);
        for (const auto& w : worlds) addFolder(w.empty() ? "DnD Toolbox" : w + "/DnD Toolbox", BundlePart::World);
        // What the app reads from the world's notes without a link to them.
        for (const auto& n : vault.notes()) {
            const bool here = n.folder.empty() || std::any_of(worlds.begin(), worlds.end(),
                                                              [&](const std::string& w) { return under(n.path, w); });
            if (!here || inOther(n.path)) continue;
            const std::string title = toLower(trim(n.title));
            bool app = isTableNote(n) || under(n.path, "Templates") || n.path.find("/Templates/") != std::string::npos;
            for (const char* t : {"timeline", "calendar", "talespire minis", "ambience presets", "music", "npc tables"})
                app = app || title == t;
            for (const auto& t : n.tags) app = app || equalsIgnoreCase(t, "calendar");
            if (app) add(n.path, BundlePart::World);
        }
        while (!toRead.empty()) {
            const std::string path = std::move(toRead.front());
            toRead.pop_front();
            follow(path);
        }
        addFolder(kAudioFolder, BundlePart::Audio);
        std::sort(plan.files.begin(), plan.files.end(),
                  [](const BundleFile& a, const BundleFile& b) { return a.path < b.path; });
        plan.otherCampaignLinks = static_cast<int>(leftOut.size());
    }
};

// A file's content as it goes into the vault at `root`: pictures' full paths, and a character keeps the player link it
// has here when the zip's copy came without one.
std::string fitted(std::string data, const std::string& path, const std::string& root,
                   const std::optional<std::string>& existing) {
    if (lowerExtension(path) != ".json") return data;
    if (data.find(kInVault) != std::string::npos)
        data = withStrings(data, [&](const std::string& s) {
            if (!startsWith(s, kInVault)) return s;
            const std::string rel = s.substr(std::string(kInVault).size());
            return safeBundlePath(rel) ? (fs::u8path(root) / fs::u8path(rel)).u8string() : std::string();
        });
    if (existing && isCharacterFile(path)) {
        const json now = json::parse(data, nullptr, false);
        if (now.is_object() && !now.contains("playerToken")) data = withPlayerLinkOf(data, *existing);
    }
    return data;
}

std::string freeName(const std::string& full) {
    const fs::path p = fs::u8path(full);
    std::error_code ec;
    for (int n = 2;; ++n) {
        const fs::path other =
            p.parent_path() / fs::u8path(p.stem().u8string() + " " + std::to_string(n) + p.extension().u8string());
        if (!fs::exists(other, ec)) return other.u8string();
    }
}

} // namespace

std::size_t BundlePlan::count(BundlePart part) const {
    return static_cast<std::size_t>(
        std::count_if(files.begin(), files.end(), [&](const BundleFile& f) { return f.part == part; }));
}
std::uintmax_t BundlePlan::size(BundlePart part) const {
    std::uintmax_t sum = 0;
    for (const auto& f : files)
        if (f.part == part) sum += f.size;
    return sum;
}

BundlePlan planBundle(const VaultIndex& vault, const BundleWish& wish) {
    if (wish.campaigns.empty()) return {};
    Planner p(vault, wish);
    p.run();
    return std::move(p.plan);
}

std::string placeInVault(const std::string& path, const std::string& root) {
    const std::string p = slashes(path);
    std::string r = slashes(root);
    while (!r.empty() && r.back() == '/') r.pop_back();
    if (r.empty() || p.size() <= r.size() + 1 || p[r.size()] != '/') return "";
    const std::string head = p.substr(0, r.size());
    const bool drive = r.size() > 1 && r[1] == ':';
    if (drive ? !equalsIgnoreCase(head, r) : head != r) return "";
    const std::string rel = p.substr(r.size() + 1);
    return rel.find("..") == std::string::npos ? rel : "";
}

std::string withPlayerLinkOf(const std::string& data, const std::string& current) {
    const json old = json::parse(current, nullptr, false);
    json now = json::parse(data, nullptr, false);
    if (!old.is_object() || !now.is_object()) return data;
    const std::string mine = old.value("playerToken", json()).dump(), theirs = now.value("playerToken", json()).dump();
    if (mine == theirs) return data;
    if (old.contains("playerToken"))
        now["playerToken"] = old["playerToken"];
    else
        now.erase("playerToken");
    return now.dump(2) + "\n";
}

bool isMovableSetting(const std::string& key) {
    for (const char* stays : {"vault_path", "campaign_folder", "fivetools_data_dir", "last_seen_version",
                              "last_update_check", "symbiote_token", "window_x", "window_y", "window_width",
                              "window_height", "maximized", "frame_style", "backup_dir", "setup", "shared_pages"})
        if (key == stays) return false;
    return !startsWith(key, "cloud_"); // the links' part travels apart, the token never
}

namespace {
constexpr const char* kAppFiles[] = {"dice_macros.txt",      "favorite_names.txt", "loot_presets.json",
                                     "map_scales.txt",       "reference_pins.txt", "region_biomes.txt",
                                     "talespire_matches.txt"};
} // namespace

bool isMovableAppFile(const std::string& name) {
    return std::any_of(std::begin(kAppFiles), std::end(kAppFiles), [&](const char* f) { return name == f; }) ||
           ((startsWith(name, "spell-lists/") || startsWith(name, "homebrew/")) && safeBundlePath(name));
}

std::map<std::string, std::string> movableAppFiles(const std::string& configDir) {
    std::map<std::string, std::string> out;
    std::error_code ec;
    const fs::path dir = fs::u8path(configDir);
    for (const char* name : kAppFiles)
        if (fs::is_regular_file(dir / name, ec)) out[name] = (dir / name).u8string();
    for (const char* folder : {"spell-lists", "homebrew"})
        for (fs::recursive_directory_iterator it(dir / folder, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code one;
            const std::string rel = it->path().lexically_relative(dir).generic_u8string();
            if (it->is_regular_file(one) && safeBundlePath(rel)) out[rel] = it->path().u8string();
        }
    return out;
}

std::string writeBundle(const BundlePlan& plan, const BundleSpec& spec, const std::string& zipPath,
                        BundleProgress* progress) {
    const bool move = spec.kind == BundleKind::Move;
    if (progress) progress->total = static_cast<int>(plan.files.size());
    ZipWriter zip(zipPath);
    json about = {{"format", kFormat},
                  {"kind", move ? "move" : "co-dm"},
                  {"app", spec.appVersion},
                  {"made", spec.made},
                  {"campaigns", spec.campaigns}};
    if (move && !spec.cloud.url.empty() && !spec.cloud.syncKey.empty())
        about["playerPages"] = {
            {"url", spec.cloud.url}, {"syncKey", spec.cloud.syncKey}, {"campaigns", spec.cloud.campaigns}};
    if (move && !spec.settings.empty()) {
        json& kept = about["settings"] = json::object();
        for (const auto& [key, value] : spec.settings)
            if (isMovableSetting(key)) kept[key] = value;
    }
    zip.add(kManifest, about.dump(2) + "\n");
    for (const auto& f : plan.files) {
        if (progress) {
            if (progress->stop) return "Stopped.";
            ++progress->done;
        }
        if (f.part == BundlePart::Audio && !spec.audio) continue;
        if (!move && endsWith(f.path, "DnD Toolbox/Invite.json")) continue; // the code that lets players in
        auto data = readFile(f.source);
        if (!data) return "Couldn't read " + f.path + ".";
        if (lowerExtension(f.path) == ".json") {
            data = withStrings(*data, [&](const std::string& s) {
                if (!isFullPath(s) || !isPicture(s)) return s;
                if (const std::string rel = placeInVault(s, spec.vaultRoot); !rel.empty()) return kInVault + rel;
                const auto at = plan.outside.find(s);
                return at == plan.outside.end() ? s : kInVault + at->second;
            });
            if (!move && data->find("\"playerToken\"") != std::string::npos) {
                json j = json::parse(*data, nullptr, false);
                // A file that can't be read can't be cleaned either.
                if (j.is_discarded()) return "Couldn't take the player link out of " + f.path + ".";
                dropTokens(j);
                data = j.dump(2) + "\n";
            }
        }
        if (!zip.add(kVault + f.path, *data)) return zip.error();
    }
    if (move)
        for (const auto& [name, source] : spec.appFiles)
            if (const auto data = readFile(source)) zip.add(kApp + name, *data);
    return zip.finish() ? "" : zip.error();
}

std::optional<Bundle> openBundle(const std::string& zipPath, std::string* error) {
    auto zip = ZipReader::open(zipPath, error);
    if (!zip) return std::nullopt;
    const auto no = [&](const char* why) {
        if (error) *error = why;
        return std::nullopt;
    };
    const auto* about = zip->find(kManifest);
    const auto text = about ? zip->read(*about) : std::nullopt;
    const json j = text ? json::parse(*text, nullptr, false) : json();
    if (!j.is_object()) return no("That zip isn't a DnD Toolbox export.");
    try {
        if (j.value("format", 0) > kFormat)
            return no("That export was made by a newer version of the app. Update this one first.");
        Bundle b;
        b.kind = j.value("kind", "") == "move" ? BundleKind::Move : BundleKind::CoDm;
        b.campaigns = j.value("campaigns", std::vector<std::string>{});
        b.campaigns.erase(std::remove_if(b.campaigns.begin(), b.campaigns.end(),
                                         [](const std::string& c) { return !safeBundlePath(c); }),
                          b.campaigns.end());
        b.appVersion = j.value("app", "");
        b.made = j.value("made", "");
        if (b.kind == BundleKind::Move) {
            if (const auto pages = j.find("playerPages"); pages != j.end() && pages->is_object()) {
                b.cloud = {pages->value("url", ""), pages->value("syncKey", ""), pages->value("campaigns", "")};
                if (!startsWith(b.cloud.url, "https://")) b.cloud = {};
            }
            for (const auto& [key, value] : j.value("settings", std::map<std::string, std::string>{}))
                if (isMovableSetting(key) && value.find('\n') == std::string::npos) b.settings[key] = value;
        }
        b.zip = std::move(*zip);
        return b;
    } catch (const json::exception&) {
        return no("That export is damaged.");
    }
}

bool safeBundlePath(const std::string& path) {
    if (path.empty() || path.size() > 1000 || path[0] == '/' || path.find('\\') != std::string::npos) return false;
    for (const char c : path)
        if (static_cast<unsigned char>(c) < 32) return false;
    if (path.size() > 1 && path[1] == ':') return false;
#ifdef _WIN32
    if (path.find_first_of(":*?\"<>|") != std::string::npos) return false;
#endif
    for (std::size_t at = 0; at <= path.size();) {
        const std::size_t end = std::min(path.size(), path.find('/', at));
        if (end == at || path[at] == '.') return false; // "a//b", "..", ".obsidian"
        at = end + 1;
    }
    return true;
}

std::vector<ImportFile> compareBundle(const Bundle& bundle, const std::string& vaultRoot, BundleProgress* progress) {
    std::vector<ImportFile> out;
    if (progress) progress->total = static_cast<int>(bundle.zip.entries().size());
    for (const auto& e : bundle.zip.entries()) {
        if (progress) {
            if (progress->stop) return {};
            ++progress->done;
        }
        if (!startsWith(e.name, kVault)) continue;
        ImportFile f;
        f.path = e.name.substr(std::string(kVault).size());
        if (!safeBundlePath(f.path)) continue;
        f.entry = e.name;
        f.size = e.size;
        f.canKeepBoth = ("/" + f.path).find("/DnD Toolbox/") == std::string::npos;
        const std::string full = (fs::u8path(vaultRoot) / fs::u8path(f.path)).u8string();
        if (fileStamp(full).exists) {
            const auto existing = readFile(full);
            // A plain file is compared by its checksum, without unpacking it.
            const bool plain = existing && existing->size() == e.size && crc32(*existing) == e.crc;
            f.state = ImportState::Changed;
            if (plain)
                f.state = ImportState::Same;
            else if (existing && lowerExtension(f.path) == ".json")
                if (const auto data = bundle.zip.read(e);
                    data && fitted(*data, f.path, vaultRoot, existing) == *existing)
                    f.state = ImportState::Same;
        }
        out.push_back(std::move(f));
    }
    std::sort(out.begin(), out.end(), [](const ImportFile& a, const ImportFile& b) { return a.path < b.path; });
    return out;
}

bool importReady(const std::vector<ImportFile>& files) {
    return std::none_of(files.begin(), files.end(), [](const ImportFile& f) {
        return f.state == ImportState::Changed && f.choice == ImportChoice::None;
    });
}

std::string importRecordToJson(const ImportRecord& r) {
    json files = json::array();
    for (const auto& f : r.files) files.push_back({{"path", f.path}, {"backup", f.backup}, {"crc", f.crc}});
    return json{{"vault", r.vaultRoot}, {"made", r.made},       {"campaigns", r.campaigns},
                {"files", files},       {"folders", r.folders}, {"settings", r.settingsBefore}}
               .dump(1) +
           "\n";
}

std::optional<ImportRecord> importRecordFromJson(const std::string& text) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return std::nullopt;
    try {
        ImportRecord r;
        r.vaultRoot = j.at("vault");
        r.made = j.at("made");
        r.campaigns = j.at("campaigns").get<std::vector<std::string>>();
        r.folders = j.at("folders").get<std::vector<std::string>>();
        r.settingsBefore = j.at("settings").get<std::map<std::string, std::string>>();
        for (const auto& f : j.at("files")) r.files.push_back({f.at("path"), f.at("backup"), f.at("crc")});
        return r;
    } catch (const json::exception&) {
        return std::nullopt;
    }
}

ImportRecord importBundle(const Bundle& bundle, const std::vector<ImportFile>& files, const std::string& vaultRoot,
                          const BackupKeep& backup, const std::string& configDir, BundleProgress* progress) {
    ImportRecord r;
    r.vaultRoot = vaultRoot;
    r.campaigns = bundle.campaigns;
    Rng rng;
    if (progress) progress->total = static_cast<int>(files.size());

    const auto put = [&](const std::string& label, std::string full, const std::string& data,
                         const std::optional<std::string>& existing, bool both) {
        std::string error;
        if (existing && both) full = freeName(full);
        const bool replaces = existing && !both;
        const std::string kept = replaces ? backup(full, *existing, &error) : "";
        if (replaces && kept.empty()) {
            r.errors.push_back(label + " (couldn't back up the old one: " + error + ")");
            return;
        }
        std::vector<std::string> made;
        std::error_code ec;
        for (fs::path dir = fs::u8path(full).parent_path(); !dir.empty() && !fs::exists(dir, ec) && dir.has_filename();
             dir = dir.parent_path())
            made.push_back(dir.u8string());
        r.folders.insert(r.folders.end(), made.rbegin(), made.rend());
        if (!writeFileAtomic(full, data, &error)) {
            r.errors.push_back(label + " (" + error + ")");
            return;
        }
        r.files.push_back({full, kept, crc32(data)});
        ++(replaces ? r.replaced : r.added);
    };

    for (const auto& f : files) {
        if (progress) ++progress->done;
        if (f.state == ImportState::Same ||
            (f.state == ImportState::Changed && f.choice != ImportChoice::Replace && f.choice != ImportChoice::Both))
            continue;
        const auto* entry = bundle.zip.find(f.entry);
        const auto data = entry ? bundle.zip.read(*entry) : std::nullopt;
        if (!data || !safeBundlePath(f.path)) {
            r.errors.push_back(f.path + " (damaged in the zip)");
            continue;
        }
        const std::string full = (fs::u8path(vaultRoot) / fs::u8path(f.path)).u8string();
        const auto existing = fileStamp(full).exists ? readFile(full) : std::nullopt;
        if (existing && f.state == ImportState::New) { // it came in the meantime (a sync): never overwritten unasked
            r.errors.push_back(f.path + " (it appeared in the vault meanwhile, and was left alone)");
            continue;
        }
        const bool both = existing && f.choice == ImportChoice::Both && f.canKeepBoth;
        std::string content = fitted(*data, f.path, vaultRoot, existing);
        // Two notes with one ID would both be the one a map means: the copy beside yours gets its own.
        if (both && lowerExtension(f.path) == ".md" && content.find(kNoteIdKey) != std::string::npos)
            if (auto own = withNoteId(content, newNoteId(rng))) content = std::move(*own);
        put(f.path, full, content, existing, both);
    }
    if (!configDir.empty())
        for (const auto& e : bundle.zip.entries()) {
            const std::string name = startsWith(e.name, kApp) ? e.name.substr(std::string(kApp).size()) : "";
            if (!isMovableAppFile(name)) continue;
            const auto data = bundle.zip.read(e);
            if (!data) {
                r.errors.push_back(name + " (damaged in the zip)");
                continue;
            }
            const fs::path dir = fs::u8path(configDir);
            const std::string full = (dir / fs::u8path(name)).u8string();
            const auto existing = fileStamp(full).exists ? readFile(full) : std::nullopt;
            if (existing != data) put(name, full, *data, existing, false);
        }
    return r;
}

int undoImport(const ImportRecord& record, const BackupRead& backups, std::vector<std::string>* skipped) {
    int back = 0;
    for (const auto& f : record.files) {
        const auto now = readFile(f.path);
        const auto old = f.backup.empty() ? std::nullopt : backups(f.backup);
        const bool untouched = now && crc32(*now) == f.crc;
        bool ok = false;
        if (untouched) ok = f.backup.empty() ? removeFile(f.path) : old && writeFileAtomic(f.path, *old);
        if (ok)
            ++back;
        else if (now && skipped) // a file that's gone already needs nothing
            skipped->push_back(f.path);
    }
    std::error_code ec;
    for (auto it = record.folders.rbegin(); it != record.folders.rend(); ++it)
        if (fs::is_directory(fs::u8path(*it), ec) && fs::is_empty(fs::u8path(*it), ec)) fs::remove(fs::u8path(*it), ec);
    return back;
}

} // namespace dnd
