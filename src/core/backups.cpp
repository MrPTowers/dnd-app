#include "core/backups.h"

#include "core/campaign_bundle.h"
#include "core/sessions.h"
#include "core/sha256.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/world_homebrew.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace dnd {
namespace fs = std::filesystem;
using nlohmann::json;

namespace {
constexpr long long kDay = 24 * 60 * 60, kKeepAll = 30 * kDay, kKeepWeekly = 183 * kDay, kBetween = 5 * 60;

std::string lineOf(const BackupVersion& v) {
    json j = {{"t", v.time}, {"f", v.file}, {"h", v.hash}, {"s", v.size}};
    if (!v.vault.empty()) j["v"] = v.vault;
    if (!v.why.empty()) j["why"] = v.why;
    if (v.saved) j["m"] = v.saved;
    return j.dump() + "\n";
}

std::string snapshotJson(const BackupSnapshot& s) {
    json files = json::object();
    for (const auto& [name, f] : s.files) files[name] = {{"h", f.hash}, {"s", f.size}, {"m", f.saved}};
    return json{{"vault", s.vault}, {"time", s.time}, {"byHand", s.byHand}, {"files", files}}.dump(1);
}

bool isHash(const std::string& s) {
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

std::string lastName(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    while (!path.empty() && path.back() == '/') path.pop_back();
    return path.substr(path.rfind('/') + 1);
}

std::string eachSetting(const std::string& text, const std::function<std::string(const std::string&)>& valueOr) {
    std::istringstream in(text);
    std::string out;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), shown = valueOr(key);
        if (shown == "-") continue; // left out
        if (shown.empty() || eq + 1 == line.size())
            out += line;
        else
            out.append(key).append("=").append(shown);
        out += '\n';
    }
    return out;
}
} // namespace

long long savedTime(const std::string& path) {
    std::error_code ec;
    const auto t = fs::last_write_time(fs::u8path(path), ec);
    if (ec) return 0;
    const auto ago = fs::file_time_type::clock::now() - t;
    return std::chrono::system_clock::to_time_t(std::chrono::system_clock::now() -
                                                std::chrono::duration_cast<std::chrono::system_clock::duration>(ago));
}

bool isBackedUpSetting(const std::string& key) {
    if (key == "cloud_token") return false;
    return isMovableSetting(key) || startsWith(key, "cloud_") || key == "symbiote_token";
}

std::string settingsForBackup(const std::string& text) {
    return eachSetting(text, [](const std::string& key) { return isBackedUpSetting(key) ? "" : "-"; });
}

std::string settingsLike(const std::string& now, const std::string& backup) {
    std::set<std::string> keys;
    eachSetting(backup, [&](const std::string& key) {
        keys.insert(key);
        return "";
    });
    return eachSetting(now,
                       [&](const std::string& key) { return keys.count(key) && isBackedUpSetting(key) ? "" : "-"; });
}

std::string settingsToShow(const std::string& text) {
    return eachSetting(text, [](const std::string& key) {
        const bool secret = key == "cloud_sync_key" || key == "cloud_campaigns" || key == "cloud_account" ||
                            key.find("token") != std::string::npos;
        return secret ? "(hidden)" : "";
    });
}

std::vector<BackupSource> backupSources(const VaultIndex* vault, const std::vector<std::string>& campaigns,
                                        const std::string& configDir) {
    std::map<std::string, std::string> found;
    if (vault) {
        const auto add = [&](const std::string& path) { found["vault/" + path] = vault->absolutePath(path); };
        std::set<std::string> folders{"DnD Toolbox"};
        for (const auto& c : campaigns) {
            folders.insert(c.empty() ? "DnD Toolbox" : c + "/DnD Toolbox");
            if (std::string w; worldFolderOfCampaign(c, w))
                folders.insert(w.empty() ? "DnD Toolbox" : w + "/DnD Toolbox");
        }
        for (const auto& folder : folders) {
            std::error_code ec;
            const fs::path root = fs::u8path(vault->absolutePath(folder));
            for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end; it.increment(ec)) {
                std::error_code one;
                if (it->path().filename().u8string().rfind('.', 0) == 0) {
                    if (it->is_directory(one)) it.disable_recursion_pending();
                } else if (it->is_regular_file(one))
                    add(std::string(folder).append("/").append(it->path().lexically_relative(root).generic_u8string()));
            }
        }
        for (const auto& n : vault->notes()) {
            const std::string title = toLower(trim(n.title));
            bool app = title == "timeline" || title == "calendar";
            for (const auto& t : n.tags) app = app || t == kSessionTag || equalsIgnoreCase(t, "calendar");
            if (app) add(n.path);
        }
    }
    for (const auto& [name, path] : movableAppFiles(configDir)) found["app/" + name] = path;
    std::error_code ec;
    if (const fs::path conf = fs::u8path(configDir) / "settings.conf"; fs::exists(conf, ec))
        found[kSettingsBackup] = conf.u8string();
    std::vector<BackupSource> out;
    out.reserve(found.size());
    for (auto& [file, path] : found) out.push_back({file, std::move(path)});
    return out;
}

std::vector<bool> backupsToKeep(const std::vector<long long>& times, long long now) {
    std::vector<bool> keep(times.size(), false);
    std::map<long long, std::size_t> weekly;
    for (std::size_t i = 0; i < times.size(); ++i) {
        const long long age = now - times[i];
        if (age <= kKeepAll)
            keep[i] = true;
        else if (age <= kKeepWeekly) {
            auto [it, first] = weekly.try_emplace(times[i] / (7 * kDay), i);
            if (!first && times[i] > times[it->second]) it->second = i;
        }
    }
    for (const auto& week : weekly) keep[week.second] = true;
    return keep;
}

bool shouldKeepVersion(long long lastKept, long long now, bool changedElsewhere) {
    return changedElsewhere || now - lastKept >= kBetween || now < lastKept; // a clock set back
}

// ---- the store ----

bool BackupStore::isOpen() const {
    const std::lock_guard lock(mutex_);
    return !dir_.empty();
}
std::string BackupStore::dir() const {
    const std::lock_guard lock(mutex_);
    return dir_;
}
std::uint64_t BackupStore::used() const {
    const std::lock_guard lock(mutex_);
    return used_;
}
int BackupStore::generation() const {
    const std::lock_guard lock(mutex_);
    return generation_;
}

bool BackupStore::open(const std::string& dir, bool create, std::string* error) {
    const std::lock_guard lock(mutex_);
    dir_.clear();
    versions_.clear();
    snapshots_.clear();
    objects_.clear();
    used_ = 0;
    ++generation_;
    const std::string mark = (fs::u8path(dir) / kBackupMark).u8string();
    if (!fileStamp(mark).exists) {
        if (!create) {
            if (error) *error = "the folder " + dir + " isn't there";
            return false;
        }
        if (!writeFileAtomic(mark, "{\"format\": 1}\n", error)) return false;
    }
    dir_ = dir;
    if (load(error)) return true;
    dir_.clear();
    return false;
}

bool BackupStore::load(std::string* error) {
    std::error_code ec;
    const fs::path root = fs::u8path(dir_);
    if (fs::exists(root / "objects", ec))
        for (fs::recursive_directory_iterator it(root / "objects", ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code one;
            const std::string name = it->path().filename().u8string();
            if (!isHash(name) || !it->is_regular_file(one)) continue;
            const auto size = it->file_size(one);
            if (!one) used_ += objects_[name] = size;
        }
    if (ec) {
        if (error) *error = ec.message();
        return false;
    }
    std::ifstream in(root / "versions.jsonl", std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        const json j = json::parse(line, nullptr, false); // a line cut off by a crash is skipped
        try {
            if (!j.is_object()) continue;
            BackupVersion v{j.value("v", ""),
                            j.at("f"),
                            j.at("h"),
                            j.value("why", ""),
                            j.at("t"),
                            j.value("m", 0LL),
                            j.value("s", std::uint64_t{0})};
            if (objects_.count(v.hash)) versions_.push_back(std::move(v));
        } catch (const json::exception&) {
            continue;
        }
    }
    for (fs::directory_iterator it(root / "snapshots", ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".json") continue;
        const json j = json::parse(readFile(it->path().u8string()).value_or(""), nullptr, false);
        try {
            BackupSnapshot s;
            s.vault = j.at("vault");
            s.time = j.at("time");
            s.byHand = j.value("byHand", false);
            for (const auto& [name, f] : j.at("files").items())
                s.files[name] = {f.at("h"), f.at("s"), f.value("m", 0LL)};
            snapshots_.push_back(std::move(s));
        } catch (const json::exception&) {
            continue;
        }
    }
    std::sort(snapshots_.begin(), snapshots_.end(),
              [](const BackupSnapshot& a, const BackupSnapshot& b) { return a.time < b.time; });
    return true;
}

std::string BackupStore::objectPath(const std::string& hash) const {
    const std::lock_guard lock(mutex_);
    if (dir_.empty() || !isHash(hash)) return "";
    return (fs::u8path(dir_) / "objects" / hash.substr(0, 2) / hash).u8string();
}

bool BackupStore::store(const std::string& hash, const std::string& data, std::string* error) {
    if (dir_.empty() || !fileStamp((fs::u8path(dir_) / kBackupMark).u8string()).exists) {
        if (error) *error = "the backups folder isn't there";
        return false;
    }
    const std::string path = objectPath(hash);
    if (objects_.count(hash) && fileStamp(path).size == data.size()) return true;
    if (!writeFileAtomic(path, data, error)) return false;
    if (objects_.emplace(hash, data.size()).second) used_ += data.size();
    return true;
}

bool BackupStore::keep(BackupVersion v, const std::string& data, std::string* error) {
    const std::lock_guard lock(mutex_);
    v.hash = sha256(data);
    v.size = data.size();
    for (auto it = versions_.rbegin(); it != versions_.rend(); ++it)
        if (it->file == v.file && it->vault == v.vault) {
            if (it->hash == v.hash && (it->why == v.why || v.why.empty()) && objects_.count(v.hash)) return true;
            break;
        }
    if (!store(v.hash, data, error)) return false;
    std::ofstream out(fs::u8path(dir_) / "versions.jsonl", std::ios::binary | std::ios::app);
    out << lineOf(v);
    out.flush();
    if (!out) {
        if (error) *error = "couldn't write the list of versions";
        return false;
    }
    versions_.push_back(std::move(v));
    ++generation_;
    return true;
}

bool BackupStore::snapshot(const std::string& vault, const std::vector<BackupSource>& sources, long long now,
                           bool byHand, std::string* error) {
    BackupSnapshot s{vault, now, byHand, {}}, last;
    if (const auto all = snapshots(vault); !all.empty()) last = all.front();
    for (const auto& source : sources) {
        const FileStamp stamp = fileStamp(source.path);
        if (!stamp.exists) continue; // gone since the list was made
        const long long saved = savedTime(source.path);
        const bool settings = source.file == kSettingsBackup;
        if (const auto before = last.files.find(source.file); !settings && before != last.files.end() &&
                                                              before->second.size == stamp.size &&
                                                              before->second.saved == saved && saved < last.time) {
            const std::lock_guard lock(mutex_);
            if (objects_.count(before->second.hash)) {
                s.files[source.file] = before->second;
                continue;
            }
        }
        auto data = readFile(source.path);
        if (!data) {
            if (error) *error = "couldn't read " + source.path;
            return false;
        }
        if (settings) data = settingsForBackup(*data);
        const std::string hash = sha256(*data);
        const std::lock_guard lock(mutex_); // held per file, so saves go on meanwhile
        if (!store(hash, *data, error)) return false;
        s.files[source.file] = {hash, data->size(), saved};
    }
    const std::lock_guard lock(mutex_);
    for (const auto& other : snapshots_)
        if (other.time == s.time) ++s.time; // two in one second
    const std::string name = std::to_string(s.time) + ".json";
    if (dir_.empty() || !writeFileAtomic((fs::u8path(dir_) / "snapshots" / name).u8string(), snapshotJson(s), error))
        return false;
    snapshots_.push_back(std::move(s));
    ++generation_;
    return true;
}

void BackupStore::prune(long long now, std::uint64_t limit, const std::set<std::string>& pinned) {
    const std::lock_guard lock(mutex_);
    if (dir_.empty()) return;
    std::vector<char> dropV(versions_.size(), 0), dropS(snapshots_.size(), 0);
    { // by age: per file, and per vault for the snapshots
        std::map<std::string, std::vector<std::size_t>> groups;
        for (std::size_t i = 0; i < versions_.size(); ++i)
            groups["v" + versions_[i].vault + "\n" + versions_[i].file].push_back(i);
        for (std::size_t i = 0; i < snapshots_.size(); ++i) groups["s" + snapshots_[i].vault].push_back(i);
        for (const auto& [name, group] : groups) {
            std::vector<long long> times;
            times.reserve(group.size());
            for (const auto i : group) times.push_back(name[0] == 'v' ? versions_[i].time : snapshots_[i].time);
            const auto keep = backupsToKeep(times, now);
            for (std::size_t k = 0; k < group.size(); ++k)
                if (!keep[k]) (name[0] == 'v' ? dropV : dropS)[group[k]] = 1;
        }
    }
    if (!snapshots_.empty()) dropS.back() = 0;

    std::map<std::string, int> uses;
    std::uint64_t size = 0;
    const auto use = [&](const std::string& hash) {
        const auto o = objects_.find(hash);
        if (o != objects_.end() && uses[hash]++ == 0) size += o->second;
    };
    const auto release = [&](const std::string& hash) {
        const auto o = objects_.find(hash);
        if (o != objects_.end() && --uses[hash] == 0) size -= o->second;
    };
    for (const auto& hash : pinned) use(hash);
    for (std::size_t i = 0; i < versions_.size(); ++i)
        if (!dropV[i]) use(versions_[i].hash);
    for (std::size_t i = 0; i < snapshots_.size(); ++i)
        if (!dropS[i])
            for (const auto& f : snapshots_[i].files) use(f.second.hash);
    if (limit && size > limit) {
        std::vector<std::pair<long long, std::pair<bool, std::size_t>>> oldest;
        for (std::size_t i = 0; i < versions_.size(); ++i)
            if (!dropV[i]) oldest.push_back({versions_[i].time, {true, i}});
        for (std::size_t i = 0; i + 1 < snapshots_.size(); ++i)
            if (!dropS[i]) oldest.push_back({snapshots_[i].time, {false, i}});
        std::sort(oldest.begin(), oldest.end());
        for (const auto& [time, what] : oldest) {
            if (size <= limit) break;
            const auto [version, i] = what;
            (version ? dropV : dropS)[i] = 1;
            if (version)
                release(versions_[i].hash);
            else
                for (const auto& f : snapshots_[i].files) release(f.second.hash);
        }
    }

    const fs::path root = fs::u8path(dir_);
    std::error_code ec;
    bool changed = false;
    if (std::find(dropV.begin(), dropV.end(), 1) != dropV.end()) {
        std::vector<BackupVersion> left;
        std::string text;
        for (std::size_t i = 0; i < versions_.size(); ++i)
            if (!dropV[i]) {
                text += lineOf(versions_[i]);
                left.push_back(versions_[i]);
            }
        if (!writeFileAtomic((root / "versions.jsonl").u8string(), text)) return;
        versions_ = std::move(left);
        changed = true;
    }
    std::vector<BackupSnapshot> left;
    for (std::size_t i = 0; i < snapshots_.size(); ++i) {
        if (dropS[i] && (fs::remove(root / "snapshots" / (std::to_string(snapshots_[i].time) + ".json"), ec), !ec))
            changed = true;
        else
            left.push_back(std::move(snapshots_[i]));
    }
    snapshots_ = std::move(left);
    std::set<std::string> used = pinned; // from what's really left
    for (const auto& v : versions_) used.insert(v.hash);
    for (const auto& s : snapshots_)
        for (const auto& f : s.files) used.insert(f.second.hash);
    for (auto it = objects_.begin(); it != objects_.end();) {
        if (used.count(it->first) || (fs::remove(fs::u8path(objectPath(it->first)), ec), ec)) {
            ++it;
            continue;
        }
        used_ -= it->second;
        it = objects_.erase(it);
        changed = true;
    }
    if (changed) ++generation_;
}

std::optional<std::string> BackupStore::read(const std::string& hash) const {
    const std::string path = objectPath(hash);
    auto data = path.empty() ? std::nullopt : readFile(path);
    if (!data || sha256(*data) != hash) return std::nullopt;
    return data;
}

std::string BackupStore::known(const std::string& vault) const {
    if (vault.empty()) return vault;
    std::string moved;
    const auto see = [&](const std::string& v) {
        std::error_code ec;
        if (moved.empty() && lastName(v) == lastName(vault) && !fs::exists(fs::u8path(v), ec)) moved = v;
        return v == vault;
    };
    for (const auto& s : snapshots_)
        if (see(s.vault)) return vault;
    for (const auto& v : versions_)
        if (!v.vault.empty() && see(v.vault)) return vault;
    return moved.empty() ? vault : moved;
}

std::vector<BackupSnapshot> BackupStore::snapshots(const std::string& vault) const {
    const std::lock_guard lock(mutex_);
    const std::string v = known(vault);
    std::vector<BackupSnapshot> out;
    for (auto it = snapshots_.rbegin(); it != snapshots_.rend(); ++it)
        if (it->vault == v || it->vault == vault) out.push_back(*it);
    return out;
}

std::vector<BackupVersion> BackupStore::history(const std::string& vault, const std::string& file) const {
    const std::lock_guard lock(mutex_);
    const std::string v = known(vault);
    const bool app = startsWith(file, "app/");
    std::vector<BackupVersion> all;
    for (const auto& one : versions_)
        if (one.file == file && (app || one.vault == v || one.vault == vault)) all.push_back(one);
    for (const auto& s : snapshots_)
        if (app || s.vault == v || s.vault == vault)
            if (const auto f = s.files.find(file); f != s.files.end())
                all.push_back({s.vault, file, f->second.hash, "snapshot", s.time, f->second.saved, f->second.size});
    std::stable_sort(all.begin(), all.end(),
                     [](const BackupVersion& a, const BackupVersion& b) { return a.time > b.time; });
    std::vector<BackupVersion> out;
    std::map<std::string, std::size_t> seen;
    for (auto& one : all) {
        const auto [it, fresh] = seen.try_emplace(one.hash, out.size());
        if (fresh)
            out.push_back(std::move(one));
        else if (out[it->second].why == "snapshot" && one.why != "snapshot")
            out[it->second].why = one.why; // the reason says more
    }
    return out;
}

std::vector<std::string> BackupStore::files(const std::string& vault) const {
    const std::lock_guard lock(mutex_);
    const std::string v = known(vault);
    std::set<std::string> out;
    for (const auto& one : versions_)
        if (startsWith(one.file, "app/") || one.vault == v || one.vault == vault) out.insert(one.file);
    for (const auto& s : snapshots_)
        for (const auto& f : s.files)
            if (startsWith(f.first, "app/") || s.vault == v || s.vault == vault) out.insert(f.first);
    return {out.begin(), out.end()};
}

long long BackupStore::lastKept(const std::string& vault, const std::string& file) const {
    const std::lock_guard lock(mutex_);
    for (auto it = versions_.rbegin(); it != versions_.rend(); ++it)
        if (it->file == file && it->vault == vault) return it->time;
    return 0;
}

long long BackupStore::lastSnapshot(const std::string& vault) const {
    const auto all = snapshots(vault);
    return all.empty() ? 0 : all.front().time;
}

bool BackupStore::moveTo(const std::string& dir, std::string* error) {
    const std::lock_guard lock(mutex_);
    std::error_code ec;
    const fs::path from = fs::u8path(dir_), to = fs::u8path(dir);
    if (dir_.empty() || fs::exists(to / kBackupMark, ec)) return open(dir, true, error);
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code one;
        if (it->is_regular_file(one)) files.push_back(it->path().lexically_relative(from));
    }
    // The mark goes last: a folder that has it has everything.
    std::stable_partition(files.begin(), files.end(), [](const fs::path& p) { return p != fs::path(kBackupMark); });
    for (const auto& file : files) {
        if (!ec) fs::create_directories((to / file).parent_path(), ec);
        if (!ec) fs::copy_file(from / file, to / file, fs::copy_options::overwrite_existing, ec);
        if (!ec && fs::file_size(from / file, ec) != fs::file_size(to / file, ec))
            ec = std::make_error_code(std::errc::io_error);
        if (ec) {
            if (error) *error = ec.message();
            return false; // the old folder is untouched and stays in use
        }
    }
    if (!open(dir, false, error)) return false;
    for (const auto& file : files) fs::remove(from / file, ec);
    std::vector<fs::path> folders{from};
    for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec))
        folders.push_back(it->path());
    for (auto it = folders.rbegin(); it != folders.rend(); ++it)
        if (fs::is_directory(*it, ec) && fs::is_empty(*it, ec)) fs::remove(*it, ec);
    return true;
}

// ---- restoring ----

std::string backupTarget(const std::string& file, const std::string& vaultRoot, const std::string& configDir) {
    const bool app = startsWith(file, "app/");
    if (!app && !startsWith(file, "vault/")) return "";
    const std::string rel = file.substr(app ? 4 : 6), &root = app ? configDir : vaultRoot;
    if (root.empty() || !safeBundlePath(rel)) return "";
    return (fs::u8path(root) / fs::u8path(rel)).u8string();
}

std::vector<RestoreItem> compareSnapshot(const BackupStore& store, const BackupSnapshot& snapshot,
                                         const std::vector<BackupSource>& now, const std::string& vaultRoot,
                                         const std::string& configDir) {
    std::vector<RestoreItem> out;
    for (const auto& [file, f] : snapshot.files) {
        const std::string target = backupTarget(file, vaultRoot, configDir);
        if (target.empty() || store.objectPath(f.hash).empty()) continue;
        auto data = fileStamp(target).exists ? readFile(target) : std::nullopt;
        if (data && file == kSettingsBackup) {
            const auto then = store.read(f.hash);
            if (then && settingsLike(*data, *then) == *then) continue;
            data = settingsForBackup(*data);
        }
        if (!data)
            out.push_back({file, f.hash, RestoreItem::State::Missing, true});
        else if (data->size() != f.size || sha256(*data) != f.hash)
            out.push_back({file, f.hash, RestoreItem::State::Changed, true});
    }
    for (const auto& source : now)
        if (!snapshot.files.count(source.file) && source.file != kSettingsBackup)
            out.push_back({source.file, "", RestoreItem::State::Newer, false});
    std::sort(out.begin(), out.end(), [](const RestoreItem& a, const RestoreItem& b) { return a.file < b.file; });
    return out;
}

bool restoreBackup(const BackupStore& store, const std::string& hash, const std::string& target, std::string* error) {
    auto data = store.read(hash);
    if (!data) {
        if (error) *error = "the backup is missing or damaged";
        return false;
    }
    if (target.find("/Characters/") != std::string::npos || target.find("\\Characters\\") != std::string::npos)
        if (const auto now = readFile(target)) *data = withPlayerLinkOf(*data, *now);
    const KeepVersion why("restore");
    return writeFileAtomic(target, *data, error);
}

} // namespace dnd
