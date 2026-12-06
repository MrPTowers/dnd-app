#include "core/world_homebrew.h"
#include "core/json_util.h"

#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace dnd {

// Every 5etools property the workshop keeps (the kinds above plus the parts classes and species
// are made of: subclass, classFeature, subclassFeature, subrace).
static const std::vector<std::string>& workshopProps();
// The entry with the features (from a 5etools file's feature list) that belong to it, under
// "dndToolboxFeatures", sorted by level.
static nlohmann::json joinFeatures(const std::string& prop, nlohmann::json entry, const nlohmann::json& features);

using nlohmann::json;

const std::vector<WorkshopKind>& workshopKinds() {
    static const std::vector<WorkshopKind> kinds = {
        {"monster", "Monsters"},    {"item", "Items"},   {"magicvariant", "Item variants"},
        {"spell", "Spells"},        {"feat", "Feats"},   {"class", "Classes"},
        {"subclass", "Subclasses"}, {"race", "Species"}, {"background", "Backgrounds"}};
    return kinds;
}

const std::vector<std::string>& workshopProps() {
    static const std::vector<std::string> props = {"monster", "item",      "magicvariant", "spell",           "feat",
                                                   "class",   "subclass",  "classFeature", "subclassFeature", "race",
                                                   "subrace", "background"};
    return props;
}

bool worldFolderOfCampaign(const std::string& campaignFolder, std::string& world) {
    std::string path = campaignFolder;
    std::replace(path.begin(), path.end(), '\\', '/');
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = std::min(path.find('/', start), path.size());
        if (equalsIgnoreCase(path.substr(start, slash - start), "Campaigns")) {
            world = start == 0 ? "" : path.substr(0, start - 1);
            return true;
        }
        start = slash + 1;
    }
    return false;
}

std::string worldHomebrewPath(const std::string& worldFolder) {
    return (worldFolder.empty() ? "" : worldFolder + "/") + "DnD Toolbox/Homebrew.json";
}

namespace {

// "Sagar Homebrew" -> "SagarHomebrew": 5etools source ids have no spaces or punctuation.
std::string idFrom(const std::string& name) {
    std::string out;
    for (const char ch : name)
        if (std::isalnum(static_cast<unsigned char>(ch))) out += ch;
    return out.empty() ? "WorldHomebrew" : out;
}

std::string abbreviationFrom(const std::string& name) {
    std::string out;
    for (const char ch : name)
        if (std::isalnum(static_cast<unsigned char>(ch)) && out.size() < 8)
            out += static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out.empty() ? "BREW" : out;
}

json& source(json& doc) { return doc["_meta"]["sources"][0]; }

// Does the feature `f` belong to the class or subclass `entry`?
bool featureOf(const std::string& prop, const json& entry, const json& f) {
    if (!f.is_object()) return false;
    if (prop == "race")
        return jsonString(f, "raceName") == jsonString(entry, "name") &&
               jsonString(f, "raceSource") == jsonString(entry, "source");
    if (prop == "class")
        return jsonString(f, "className") == jsonString(entry, "name") &&
               jsonString(f, "classSource") == jsonString(entry, "source");
    const std::string shortName =
        jsonString(entry, "shortName").empty() ? jsonString(entry, "name") : jsonString(entry, "shortName");
    return jsonString(f, "className") == jsonString(entry, "className") &&
           jsonString(f, "classSource") == jsonString(entry, "classSource") &&
           jsonString(f, "subclassShortName") == shortName &&
           jsonString(f, "subclassSource") == jsonString(entry, "source");
}

const char* const kFeatureIdentity[] = {"source",         "className", "classSource", "subclassShortName",
                                        "subclassSource", "raceName",  "raceSource"};

// Where the workshop keeps the parts inside an entry while editing it.
const char* partsKey(const std::string& prop) { return prop == "race" ? "dndToolboxSubraces" : "dndToolboxFeatures"; }

} // namespace

std::string featurePropOf(const std::string& prop) {
    return prop == "class" ? "classFeature" : prop == "subclass" ? "subclassFeature" : prop == "race" ? "subrace" : "";
}

json joinFeatures(const std::string& prop, json entry, const json& features) {
    json list = json::array();
    if (features.is_array())
        for (const auto& f : features) {
            if (!featureOf(prop, entry, f)) continue;
            json own = f;
            for (const char* key : kFeatureIdentity) own.erase(key);
            list.push_back(own);
        }
    std::stable_sort(list.begin(), list.end(),
                     [](const json& a, const json& b) { return a.value("level", 0) < b.value("level", 0); });
    // Class features marked as where the subclass is chosen.
    if (prop == "class" && entry.contains("classFeatures") && entry["classFeatures"].is_array())
        for (const auto& ref : entry["classFeatures"]) {
            if (!ref.is_object() || !ref.value("gainSubclassFeature", false)) continue;
            const std::string r = jsonString(ref, "classFeature");
            for (auto& f : list)
                if (r.rfind(jsonString(f, "name") + "|", 0) == 0 && r.size() > 2 &&
                    r.substr(r.rfind('|') + 1) == std::to_string(f.value("level", 0)))
                    f["gainSubclassFeature"] = true;
        }
    entry.erase("classFeatures");
    entry.erase("subclassFeatures");
    entry[partsKey(prop)] = list;
    return entry;
}

WorldHomebrew WorldHomebrew::fresh(const std::string& name) {
    const std::string world = trim(name).empty() ? std::string("World") : trim(name);
    WorldHomebrew h;
    h.id_ = idFrom(world) + "Homebrew";
    h.doc_ = json{{"_meta",
                   {{"sources", json::array({{{"json", h.id_},
                                              {"abbreviation", abbreviationFrom(world)},
                                              {"full", world + " Homebrew"},
                                              {"authors", json::array({"DnD Toolbox"})},
                                              {"convertedBy", json::array()},
                                              {"version", "1"}}})},
                    {"dateAdded", 0},
                    {"dateLastModified", 0}}}};
    return h;
}

WorldHomebrew WorldHomebrew::parse(const std::string& text, const std::string& name, std::string* error) {
    json doc = json::parse(text, nullptr, false);
    const bool ok = doc.is_object() && doc.contains("_meta") && doc["_meta"].contains("sources") &&
                    doc["_meta"]["sources"].is_array() && !doc["_meta"]["sources"].empty() &&
                    doc["_meta"]["sources"][0].contains("json") && doc["_meta"]["sources"][0]["json"].is_string();
    if (!ok) {
        if (error) *error = doc.is_discarded() ? "the file isn't valid JSON" : "the file has no homebrew source";
        return fresh(name);
    }
    WorldHomebrew h;
    h.doc_ = std::move(doc);
    h.id_ = source(h.doc_)["json"].get<std::string>();
    return h;
}

std::string WorldHomebrew::title() const {
    const json& s = doc_["_meta"]["sources"][0];
    return s.value("full", id_);
}

std::string WorldHomebrew::abbreviation() const {
    const json& s = doc_["_meta"]["sources"][0];
    return s.value("abbreviation", id_);
}

void WorldHomebrew::rename(const std::string& title, const std::string& abbreviation) {
    if (!trim(title).empty()) source(doc_)["full"] = trim(title);
    if (!trim(abbreviation).empty()) source(doc_)["abbreviation"] = trim(abbreviation);
}

const json& WorldHomebrew::entries(const std::string& prop) const {
    static const json empty = json::array();
    const auto it = doc_.find(prop);
    return it != doc_.end() && it->is_array() ? *it : empty;
}

int WorldHomebrew::find(const std::string& prop, const std::string& name) const {
    const json& list = entries(prop);
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].is_object() && equalsIgnoreCase(list[i].value("name", ""), name)) return static_cast<int>(i);
    return -1;
}

int WorldHomebrew::put(const std::string& prop, json entry, int replace) {
    entry["source"] = id_;
    if (prop == "magicvariant") entry["inherits"]["source"] = id_; // the items it makes use this source
    json& list = doc_[prop];
    if (!list.is_array()) list = json::array();
    int at = replace >= 0 && replace < static_cast<int>(list.size()) ? replace : find(prop, entry.value("name", ""));
    if (at < 0) {
        list.push_back(std::move(entry));
        at = static_cast<int>(list.size()) - 1;
    } else {
        list[static_cast<std::size_t>(at)] = std::move(entry);
    }
    return at;
}

bool WorldHomebrew::remove(const std::string& prop, int index) {
    const auto it = doc_.find(prop);
    if (it == doc_.end() || !it->is_array() || index < 0 || index >= static_cast<int>(it->size())) return false;
    const std::string featureProp = featurePropOf(prop);
    if (!featureProp.empty() && doc_.contains(featureProp) && doc_[featureProp].is_array()) {
        json& features = doc_[featureProp];
        const json entry = (*it)[static_cast<std::size_t>(index)];
        json kept = json::array();
        for (const auto& f : features)
            if (!featureOf(prop, entry, f)) kept.push_back(f);
        if (kept.empty())
            doc_.erase(featureProp);
        else
            features = kept;
    }
    const auto at = doc_.find(prop); // the erase above may have moved things
    at->erase(static_cast<std::size_t>(index));
    if (at->empty()) doc_.erase(at);
    return true;
}

json WorldHomebrew::withFeatures(const std::string& prop, int index) const {
    const json& list = entries(prop);
    if (index < 0 || index >= static_cast<int>(list.size())) return nullptr;
    return joinFeatures(prop, list[static_cast<std::size_t>(index)], entries(featurePropOf(prop)));
}

int WorldHomebrew::putWithFeatures(const std::string& prop, json entry, int replace) {
    const std::string featureProp = featurePropOf(prop);
    if (featureProp.empty()) return put(prop, std::move(entry), replace);
    json features = entry.value(partsKey(prop), json::array());
    entry.erase(partsKey(prop));
    // The old version's features go (it may have had another name).
    const json& list = entries(prop);
    int at = replace >= 0 && replace < static_cast<int>(list.size()) ? replace : find(prop, entry.value("name", ""));
    if (at >= 0) {
        const json old = list[static_cast<std::size_t>(at)];
        if (doc_.contains(featureProp) && doc_[featureProp].is_array()) {
            json kept = json::array();
            for (const auto& f : doc_[featureProp])
                if (!featureOf(prop, old, f)) kept.push_back(f);
            doc_[featureProp] = kept;
        }
    }
    entry["source"] = id_;
    const std::string name = jsonString(entry, "name");
    if (prop == "subclass" && jsonString(entry, "shortName").empty()) entry["shortName"] = name;
    std::stable_sort(features.begin(), features.end(),
                     [](const json& a, const json& b) { return a.value("level", 0) < b.value("level", 0); });
    json refs = json::array();
    json& out = doc_[featureProp];
    if (!out.is_array()) out = json::array();
    for (json f : features) {
        if (!f.is_object() || trim(jsonString(f, "name")).empty()) continue;
        if (prop == "race") { // subraces: no levels or references
            f["source"] = id_;
            f["raceName"] = name;
            f["raceSource"] = id_;
            out.push_back(f);
            continue;
        }
        const int level = std::clamp(f.value("level", 1), 1, 20);
        const bool gain = f.value("gainSubclassFeature", false);
        f.erase("gainSubclassFeature");
        f["level"] = level;
        f["source"] = id_;
        if (prop == "class") {
            f["className"] = name;
            f["classSource"] = id_;
            const std::string ref = jsonString(f, "name") + "|" + name + "|" + id_ + "|" + std::to_string(level);
            refs.push_back(gain ? json{{"classFeature", ref}, {"gainSubclassFeature", true}} : json(ref));
        } else {
            f["className"] = jsonString(entry, "className");
            f["classSource"] = jsonString(entry, "classSource");
            f["subclassShortName"] = jsonString(entry, "shortName");
            f["subclassSource"] = id_;
            refs.push_back(jsonString(f, "name") + "|" + jsonString(entry, "className") + "|" +
                           jsonString(entry, "classSource") + "|" + jsonString(entry, "shortName") + "|" + id_ + "|" +
                           std::to_string(level));
        }
        out.push_back(f);
    }
    if (out.empty()) doc_.erase(featureProp);
    if (prop != "race") entry[prop == "class" ? "classFeatures" : "subclassFeatures"] = refs;
    return put(prop, std::move(entry), at);
}

std::size_t WorldHomebrew::size() const {
    std::size_t n = 0;
    for (const auto& prop : workshopProps()) n += entries(prop).size();
    return n;
}

int WorldHomebrew::import(const std::string& text, std::string* error) {
    const json doc = json::parse(text, nullptr, false);
    if (!doc.is_object()) {
        if (error) *error = "the file isn't valid JSON";
        return -1;
    }
    // Features point at their class or subclass by source: those move to this file too.
    std::vector<std::string> theirs;
    if (doc.contains("_meta") && doc["_meta"].contains("sources") && doc["_meta"]["sources"].is_array())
        for (const auto& s : doc["_meta"]["sources"])
            if (s.contains("json") && s["json"].is_string()) theirs.push_back(s["json"].get<std::string>());
    const auto mine = [&theirs](const json& v) {
        return v.is_string() && std::find(theirs.begin(), theirs.end(), v.get<std::string>()) != theirs.end();
    };
    int count = 0;
    for (const auto& prop : workshopProps()) {
        const auto it = doc.find(prop);
        if (it == doc.end() || !it->is_array()) continue;
        for (json entry : *it) {
            if (!entry.is_object() || !entry.contains("name")) continue;
            for (const char* key : {"classSource", "subclassSource", "raceSource"})
                if (entry.contains(key) && mine(entry[key])) entry[key] = id_;
            put(prop, std::move(entry));
            ++count;
        }
    }
    return count;
}

void WorldHomebrew::touch(long long unixSeconds) {
    json& meta = doc_["_meta"];
    if (!meta.contains("dateAdded") || meta["dateAdded"] == 0) meta["dateAdded"] = unixSeconds;
    meta["dateLastModified"] = unixSeconds;
}

std::string WorldHomebrew::dump() const { return doc_.dump(2); }

json findRawEntry(const std::string& dataDir, const std::vector<std::string>& homebrew, const std::string& prop,
                  const std::string& name, const std::string& source) {
    // Base items ("Longsword") live under "baseitem"; copies of them become items.
    std::vector<std::string> keys = {prop};
    if (prop == "item") keys.emplace_back("baseitem");
    const auto search = [&](const json& doc) -> json {
        if (!doc.is_object()) return nullptr;
        for (const auto& key : keys) {
            const auto it = doc.find(key);
            if (it == doc.end() || !it->is_array()) continue;
            for (const auto& e : *it)
                if (e.is_object() && equalsIgnoreCase(e.value("name", ""), name) &&
                    (source.empty() || equalsIgnoreCase(e.value("source", ""), source)))
                    return featurePropOf(prop).empty()
                               ? e
                               : joinFeatures(prop, e, doc.value(featurePropOf(prop), json::array()));
        }
        return nullptr;
    };
    for (const auto& text : homebrew)
        if (json hit = search(json::parse(text, nullptr, false)); !hit.is_null()) return hit;
    namespace fs = std::filesystem;
    const std::string folder = prop == "monster"                        ? "bestiary"
                               : prop == "spell"                        ? "spells"
                               : prop.find("lass") != std::string::npos ? "class"
                                                                        : "";
    std::error_code ec;
    for (const auto& file : fs::directory_iterator(fs::u8path(dataDir) / fs::u8path(folder), ec)) {
        if (!file.is_regular_file(ec) || file.path().extension() != ".json") continue;
        const std::string fileName = file.path().filename().u8string();
        if (fileName.rfind("index", 0) == 0 || fileName.rfind("fluff", 0) == 0 || fileName.rfind("foundry", 0) == 0)
            continue;
        const auto text = readFile(file.path().u8string());
        if (!text || text->find("\"" + prop + "\"") == std::string::npos) continue;
        if (json hit = search(json::parse(*text, nullptr, false)); !hit.is_null()) return hit;
    }
    return nullptr;
}

} // namespace dnd
