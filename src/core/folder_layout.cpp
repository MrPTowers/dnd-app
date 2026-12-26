#include "core/folder_layout.h"

#include "core/campaign.h"
#include "core/map_route.h"
#include "core/note.h"
#include "core/reorganize.h"
#include "core/text.h"

#include <algorithm>

namespace dnd {

namespace {

constexpr int kDeepest = 6; // links followed from a note to its landmass

bool tagged(const VaultNote& n, const char* tag) {
    return std::any_of(n.tags.begin(), n.tags.end(), [tag](const std::string& t) { return equalsIgnoreCase(t, tag); });
}

std::string lastPart(const std::string& path) { return path.substr(path.rfind('/') + 1); }
std::string parentOf(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

// What a property names: link targets, or its plain text.
std::vector<std::string> named(const Note& note, const char* key) {
    std::vector<std::string> values = note.getList(key), out;
    if (values.empty() && note.has(key)) values.push_back(note.get(key, ""));
    for (const auto& v : values) {
        const auto links = parseWikiLinks(v);
        for (const auto& link : links) out.push_back(link.target);
        if (links.empty() && !trim(v).empty()) out.push_back(trim(v));
    }
    return out;
}

bool inTown(const std::string& type) { return type == "building" || type == "district" || type == "shop"; }

} // namespace

const std::vector<LayoutType>& layoutTypes() {
    static const std::vector<LayoutType> types = {
        {"landmass", "Landmasses", "Places/<landmass>", {"landmass"}},
        {"nation", "Nations", "Places/<landmass>/Nations", {"nation"}},
        {"region", "Regions", "Places/<landmass>/Regions", {"region"}},
        {"settlement", "Settlements", "Places/<landmass>/Settlements", {"settlement"}},
        {"district", "Districts", "<settlement>/Districts", {"district"}},
        {"building", "Buildings", "<settlement>/Buildings", {"building"}},
        {"shop", "Shops", "<settlement>/Buildings, or World Lore/Shops", {"shop", "dnd-toolbox/shop"}},
        {"landmark", "Landmarks", "Places/<landmass>/Landmarks", {"landmark"}},
        {"natural-feature", "Natural features", "Places/<landmass>/Natural Features", {"natural-feature"}},
        {"npc", "NPCs", "Characters/NPCs/<landmass>", {"npc"}},
        {"group", "Groups", "Groups", {"group"}},
        {"creature", "Creatures", "World Lore/Creatures", {"creature", "monster", "dnd-toolbox/monster"}},
        {"item", "Items", "World Lore/Items", {"item", "magic-item", "dnd-toolbox/item"}},
        {"god", "Gods", "World Lore/Gods", {"god"}},
        {"field", "Fields", "World Lore/Fields", {"field"}},
        {"technology", "Technology", "World Lore/Technology", {"technology"}},
        {"map", "Maps", "Maps/World and Maps/Cities", {"map", "dnd-toolbox/map"}},
    };
    return types;
}

const LayoutType* layoutType(const std::string& id) {
    for (const auto& t : layoutTypes())
        if (id == t.id) return &t;
    return nullptr;
}

std::map<std::string, std::string> nestedLayoutRules() {
    std::map<std::string, std::string> out;
    for (const auto& t : layoutTypes()) out[t.id] = kNestedLayout;
    return out;
}

std::vector<std::string> nestedLayoutFolders() {
    return {"Places",
            "Characters/NPCs",
            "Groups",
            "World Lore/Creatures",
            "World Lore/Items",
            "World Lore/Shops",
            "World Lore/Gods",
            "World Lore/Fields",
            "World Lore/Technology",
            "Maps/World",
            "Maps/Cities"};
}

FolderLayout::FolderLayout(const VaultIndex& vault, WorldScope scope, const std::string& world,
                           std::map<std::string, std::string> rules)
    : vault_(vault), scope_(std::move(scope)), base_(world.empty() ? "" : world + "/"), rules_(std::move(rules)) {
    for (auto& f : vault.folders()) folders_.insert(std::move(f));
}

std::string FolderLayout::typeOf(const VaultNote& note) {
    if (tagged(note, "shop")) return "shop";
    for (const auto& tag : note.tags)
        for (const auto& type : layoutTypes())
            if (std::any_of(type.tags.begin(), type.tags.end(),
                            [&](const char* t) { return equalsIgnoreCase(tag, t); }))
                return type.id;
    return "";
}

// The nearest folder above the note whose own note has `tag`: "Places/Tegenmar/Tegenmar.md", or the note beside the
// folder.
const VaultNote* FolderLayout::above(const VaultNote& note, const char* tag) const {
    for (std::string f = note.folder; !f.empty(); f = parentOf(f))
        for (const std::string& path : {f + "/" + lastPart(f) + ".md", f + ".md"})
            if (const VaultNote* n = vault_.find(path); n && n != &note && tagged(*n, tag)) return n;
    return nullptr;
}

// A landmass by name, also when it's spelled slightly differently or has no note yet.
std::string FolderLayout::landmassNamed(const std::string& text) const {
    const std::string name = safeNoteName(lastPart(text));
    std::string close;
    for (const VaultNote* n : vault_.withTag("landmass")) {
        if (!scope_.has(n->path)) continue;
        if (equalsIgnoreCase(n->title, name)) return n->title;
        if (close.empty() && name.size() >= 6 && editDistance(toLower(n->title), toLower(name)) <= 1) close = n->title;
    }
    return close.empty() ? name : close;
}

std::string FolderLayout::landmassOf(const VaultNote& note, int depth) {
    if (tagged(note, "landmass")) return safeNoteName(note.title);
    if (const auto known = landmasses_.find(note.path); known != landmasses_.end()) return known->second;
    if (depth >= kDeepest) return "";
    landmasses_[note.path] = ""; // notes that link each other
    std::string found;
    const auto text = vault_.text(note.path);
    const Note parsed = Note::parse(text.value_or(""));
    for (const auto& name : named(parsed, "landmass"))
        if (found.empty()) found = landmassNamed(name);
    const auto from = [&](const std::string& target) -> std::string {
        const VaultNote* n = vault_.resolve(target, note.path);
        return n && n != &note && scope_.has(n->path) ? landmassOf(*n, depth + 1) : "";
    };
    for (const char* key : {"settlement", "district", "location", "region", "nation", "place", "home"})
        for (const auto& name : named(parsed, key))
            if (found.empty()) found = from(name);
    if (found.empty())
        if (const VaultNote* n = above(note, "landmass")) found = safeNoteName(n->title);
    if (found.empty() && tagged(note, "npc")) { // the one most of the places it links to are on
        std::map<std::string, int> votes;
        for (const auto& link : note.links)
            if (const VaultNote* n = link.embed ? nullptr : vault_.resolve(link.target, note.path))
                for (const char* tag :
                     {"landmass", "nation", "region", "settlement", "district", "building", "landmark"})
                    if (tagged(*n, tag)) {
                        ++votes[from(link.target)];
                        break;
                    }
        int most = 0;
        for (const auto& [name, count] : votes)
            if (!name.empty() && count > most) found = name, most = count;
    }
    return landmasses_[note.path] = found;
}

const VaultNote* FolderLayout::settlementOf(const VaultNote& note, int depth) {
    if (tagged(note, "settlement")) return &note;
    if (depth >= kDeepest) return nullptr;
    const auto text = vault_.text(note.path);
    const Note parsed = Note::parse(text.value_or(""));
    for (const char* key : {"settlement", "district", "location", "place", "home"})
        for (const auto& name : named(parsed, key)) {
            const VaultNote* n = vault_.resolve(name, note.path);
            if (!n || n == &note || !scope_.has(n->path)) continue;
            if (tagged(*n, "settlement")) return n;
            if (tagged(*n, "district") || tagged(*n, "building"))
                if (const VaultNote* town = settlementOf(*n, depth + 1)) return town;
        }
    return above(note, "settlement");
}

std::string FolderLayout::places(const std::string& landmass) const {
    return base_ + "Places" + (landmass.empty() ? "" : "/" + landmass);
}

// The folder of what's in a town.
std::string FolderLayout::townFolder(const VaultNote& town) {
    const auto rule = rules_.find("settlement");
    std::string in = town.folder;
    if (rule != rules_.end())
        in = rule->second == kNestedLayout ? places(landmassOf(town)) + "/Settlements" : base_ + rule->second;
    else if (equalsIgnoreCase(lastPart(town.folder), town.title)) // stays where it is, in a folder of its own
        return town.folder;
    return (in.empty() ? "" : in + "/") + town.title;
}

bool FolderLayout::hasOwnFolder(const VaultNote& town, const std::string& folder) {
    if (folders_.count(folder)) return true;
    if (!towns_) {
        towns_.emplace();
        for (const VaultNote& n : vault_.notes()) {
            const std::string type = typeOf(n);
            const auto rule = rules_.find(type);
            if (!inTown(type) || rule == rules_.end() || rule->second != kNestedLayout || !scope_.has(n.path)) continue;
            if (const VaultNote* t = settlementOf(n)) towns_->insert(t->path);
        }
    }
    return towns_->count(town.path) > 0;
}

FolderLayout::Place FolderLayout::nested(const std::string& type, const std::string& title, const VaultNote* self,
                                         const VaultNote* town, const std::string& landmass) {
    const std::string where = landmass.empty() ? "" : "in " + landmass;
    if (type == "landmass") return {places(safeNoteName(title)), "a landmass has its own folder"};
    if (inTown(type) && town)
        return {townFolder(*town) + (type == "district" ? "/Districts" : "/Buildings"), "in " + town->title};
    if (type == "shop") return {base_ + "World Lore/Shops", "a shop in no town"};
    if (type == "npc") return {base_ + "Characters/NPCs" + (landmass.empty() ? "" : "/" + landmass), where};
    if (type == "settlement") {
        const std::string in = places(landmass) + "/Settlements";
        if (self && hasOwnFolder(*self, in + "/" + title)) return {in + "/" + title, "a town with places in it"};
        return {in, where};
    }
    if (type == "nation") return {places(landmass) + "/Nations", where};
    if (type == "region") return {places(landmass) + "/Regions", where};
    if (type == "district") return {places(landmass) + "/Districts", where};
    if (type == "building") return {places(landmass) + "/Buildings", where};
    if (type == "landmark") return {places(landmass) + "/Landmarks", where};
    if (type == "natural-feature") return {places(landmass) + "/Natural Features", where};
    if (type == "map") {
        const auto text = self ? vault_.text(self->path) : std::nullopt;
        const auto block = text ? findMapBlock(*text) : std::nullopt;
        const bool city = town || (block && !block->town.empty());
        return {base_ + (city ? "Maps/Cities" : "Maps/World"), city ? "a city's map" : ""};
    }
    return {base_ + layoutType(type)->shown, ""};
}

std::optional<FolderLayout::Place> FolderLayout::placeOf(const VaultNote& note) {
    const std::string type = typeOf(note);
    const auto rule = rules_.find(type);
    if (type.empty() || rule == rules_.end()) return std::nullopt;
    if (rule->second != kNestedLayout) return Place{base_ + rule->second, "the folder you chose"};
    return nested(type, note.title, &note, inTown(type) ? settlementOf(note) : nullptr, landmassOf(note));
}

std::optional<FolderLayout::Place> FolderLayout::placeForNew(const std::string& type, const std::string& title,
                                                             const VaultNote* at) {
    const bool city = type == "city-map";
    const auto rule = rules_.find(city ? "map" : type);
    if (rule == rules_.end() || (!city && !layoutType(type))) return std::nullopt;
    if (rule->second != kNestedLayout) return Place{base_ + rule->second, "the folder you chose"};
    if (city) return Place{base_ + "Maps/Cities", "a city's map"};
    return nested(type, title, nullptr, at && (inTown(type) || type == "map") ? settlementOf(*at) : nullptr,
                  at ? landmassOf(*at) : "");
}

} // namespace dnd
