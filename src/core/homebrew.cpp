#include "core/homebrew.h"

#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace dnd {

using nlohmann::json;

const std::vector<HomebrewKind>& homebrewKinds() {
    static const std::vector<HomebrewKind> kinds = {{"Monsters", {"monster"}},          {"Spells", {"spell"}},
                                                    {"Items", {"item", "baseitem"}},    {"Races", {"race", "subrace"}},
                                                    {"Classes", {"class", "subclass"}}, {"Feats", {"feat"}},
                                                    {"Backgrounds", {"background"}}};
    return kinds;
}

std::vector<HomebrewListing> parseHomebrewCatalog(const std::string& metaJson, const std::string& propsJson,
                                                  const std::string& timestampsJson) {
    const json meta = json::parse(metaJson, nullptr, false);
    const json props = json::parse(propsJson, nullptr, false);
    const json times = json::parse(timestampsJson, nullptr, false);
    std::map<std::string, HomebrewListing> byPath;
    if (!props.is_object()) return {};
    for (const auto& kind : homebrewKinds())
        for (const auto& prop : kind.props) {
            if (!props.contains(prop) || !props[prop].is_object()) continue;
            for (const auto& [path, folder] : props[prop].items()) {
                auto& l = byPath[path];
                l.path = path;
                if (std::find(l.kinds.begin(), l.kinds.end(), kind.label) == l.kinds.end())
                    l.kinds.emplace_back(kind.label);
            }
        }
    std::vector<HomebrewListing> out;
    out.reserve(byPath.size());
    for (auto& [path, l] : byPath) {
        const std::string file = path.substr(path.find('/') + 1);
        const auto semi = file.find("; ");
        l.author = semi == std::string::npos ? "" : file.substr(0, semi);
        std::string title = semi == std::string::npos ? file : file.substr(semi + 2);
        if (title.size() > 5 && title.compare(title.size() - 5, 5, ".json") == 0) title.resize(title.size() - 5);
        l.title = title;
        if (meta.is_object() && meta.contains(file) && meta[file].is_object()) {
            const json& m = meta[file];
            if (m.contains("n") && m["n"].is_array() && !m["n"].empty() && m["n"][0].is_string())
                l.title = trim(m["n"][0].get<std::string>());
            if (m.contains("a") && m["a"].is_array())
                for (const auto& a : m["a"])
                    if (a.is_string()) l.sources.push_back(a.get<std::string>());
            l.edition2024 = m.contains("e") && m["e"].is_number_integer() && m["e"].get<int>() == 1;
        }
        if (times.is_object() && times.contains(path) && times[path].is_object() && times[path].contains("m") &&
            times[path]["m"].is_number())
            l.modified = times[path]["m"].get<long long>();
        out.push_back(std::move(l));
    }
    std::sort(out.begin(), out.end(), [](const HomebrewListing& a, const HomebrewListing& b) {
        const std::string la = toLower(a.title), lb = toLower(b.title);
        return la != lb ? la < lb : a.path < b.path;
    });
    return out;
}

std::vector<const HomebrewListing*> searchHomebrew(const std::vector<HomebrewListing>& catalog,
                                                   const std::string& query, const std::string& kind) {
    std::vector<std::string> words;
    std::istringstream in(toLower(query));
    for (std::string w; in >> w;) words.push_back(w);
    std::vector<const HomebrewListing*> out;
    for (const auto& l : catalog) {
        if (!kind.empty() && std::find(l.kinds.begin(), l.kinds.end(), kind) == l.kinds.end()) continue;
        std::string haystack = toLower(l.title + " " + l.author + " " + l.path);
        for (const auto& s : l.sources) haystack += " " + toLower(s);
        if (std::all_of(words.begin(), words.end(),
                        [&haystack](const std::string& w) { return haystack.find(w) != std::string::npos; }))
            out.push_back(&l);
    }
    return out;
}

namespace {
std::string encodedPath(std::string out, const std::string& path) {
    for (const unsigned char c : path) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
            out.push_back(static_cast<char>(c));
        } else {
            char hex[4];
            std::snprintf(hex, sizeof(hex), "%%%02X", c);
            out += hex;
        }
    }
    return out;
}
} // namespace

std::string homebrewUrl(const std::string& path) {
    return encodedPath(std::string("https://raw.githubusercontent.com/") + kHomebrewRepo + "/" + kHomebrewBranch + "/",
                       path);
}

std::string homebrewPageUrl(const std::string& path) {
    return encodedPath(std::string("https://github.com/") + kHomebrewRepo + "/blob/" + kHomebrewBranch + "/", path);
}

std::vector<HomebrewSource> homebrewSources(const std::string& jsonText) {
    std::vector<HomebrewSource> out;
    const json j = json::parse(jsonText, nullptr, false);
    if (!j.is_object() || !j.contains("_meta") || !j["_meta"].is_object()) return out;
    for (const auto& s : j["_meta"].value("sources", json::array())) {
        if (!s.is_object()) continue;
        HomebrewSource src{s.value("json", ""), s.value("abbreviation", ""), s.value("full", "")};
        if (src.id.empty()) src.id = src.abbreviation;
        if (!src.id.empty()) out.push_back(std::move(src));
    }
    return out;
}

InstalledHomebrew* HomebrewManifest::find(const std::string& path) {
    for (auto& f : files)
        if (f.path == path) return &f;
    return nullptr;
}

HomebrewManifest parseHomebrewManifest(const std::string& text) {
    HomebrewManifest m;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return m;
    m.checked = j.value("checked", 0LL);
    m.vaultStatblocks = j.value("vaultStatblocks", true);
    for (const auto& f : j.value("files", json::array())) {
        if (!f.is_object()) continue;
        InstalledHomebrew h;
        h.path = f.value("path", "");
        h.title = f.value("title", "");
        h.author = f.value("author", "");
        h.modified = f.value("modified", 0LL);
        h.enabled = f.value("enabled", true);
        for (const auto& k : f.value("kinds", json::array()))
            if (k.is_string()) h.kinds.push_back(k.get<std::string>());
        for (const auto& s : f.value("sources", json::array()))
            if (s.is_object())
                h.sources.push_back({s.value("id", ""), s.value("abbreviation", ""), s.value("full", "")});
        if (!h.path.empty()) m.files.push_back(std::move(h));
    }
    return m;
}

std::string homebrewManifestJson(const HomebrewManifest& manifest) {
    json j;
    j["checked"] = manifest.checked;
    j["vaultStatblocks"] = manifest.vaultStatblocks;
    j["files"] = json::array();
    for (const auto& f : manifest.files) {
        json sources = json::array();
        for (const auto& s : f.sources)
            sources.push_back({{"id", s.id}, {"abbreviation", s.abbreviation}, {"full", s.full}});
        j["files"].push_back({{"path", f.path},
                              {"title", f.title},
                              {"author", f.author},
                              {"kinds", f.kinds},
                              {"sources", sources},
                              {"modified", f.modified},
                              {"enabled", f.enabled}});
    }
    return j.dump(1);
}

std::vector<std::string> homebrewUpdates(const HomebrewManifest& manifest,
                                         const std::vector<HomebrewListing>& catalog) {
    std::vector<std::string> out;
    for (const auto& f : manifest.files)
        for (const auto& l : catalog)
            if (l.path == f.path && l.modified > f.modified) out.push_back(f.path);
    return out;
}

// ---- Source registry --------------------------------------------------------------------------

namespace {
std::mutex& registryMutex() {
    static std::mutex m;
    return m;
}
std::map<std::string, std::string>& registry() {
    static std::map<std::string, std::string> r;
    return r;
}
} // namespace

void setHomebrewSources(std::map<std::string, std::string> sources) {
    const std::lock_guard<std::mutex> lock(registryMutex());
    registry() = std::move(sources);
}

std::string homebrewTitle(const std::string& source) {
    if (source.empty()) return "";
    const std::lock_guard<std::mutex> lock(registryMutex());
    const auto it = registry().find(source);
    return it == registry().end() ? "" : it->second;
}

// ---- Background work ---------------------------------------------------------------------------

BackgroundJob::~BackgroundJob() {
    if (thread_.joinable()) thread_.join();
}

bool BackgroundJob::start(std::function<std::string()> work) {
    if (running_) return false;
    if (thread_.joinable()) thread_.join();
    running_ = true;
    done_ = false;
    thread_ = std::thread([this, work = std::move(work)] {
        std::string error = work();
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            error_ = std::move(error);
        }
        done_ = true;
        running_ = false;
    });
    return true;
}

bool BackgroundJob::finished(std::string& error) {
    if (!done_) return false;
    done_ = false;
    const std::lock_guard<std::mutex> lock(mutex_);
    error = error_;
    return true;
}

} // namespace dnd
