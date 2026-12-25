#include "ui/backups.h"

#include "core/campaign_bundle.h"
#include "core/clock.h"
#include "core/log.h"
#include "core/sha256.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/campaign_store.h"
#include "ui/toast.h"
#include "ui/vault_store.h"

#include <imgui.h>

#include <atomic>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <filesystem>
#include <thread>
#include <unordered_map>

namespace fs = std::filesystem;

namespace MyApp {

namespace {

struct Service {
    dnd::BackupStore store;

    std::mutex mutex; // everything below, except the atomics
    std::condition_variable wake;
    std::deque<std::function<void()>> jobs;
    bool stop = false;
    std::string vault, config, dir, problem;
    bool ownDir = false; // the user's folder: never made again when it's gone
    std::uint64_t limit = 0;
    struct Seen {
        long long kept = 0;      // when its last version was kept, this run
        std::size_t written = 0; // what the app last wrote, hashed
        bool wrote = false;
    };
    std::unordered_map<std::string, Seen> files; // by full path

    std::thread worker;
    std::atomic<int> busy{0};
    std::string movedTo; // a finished move, for the UI thread to put in the settings
    bool moved = false;

    ~Service() {
        if (worker.joinable()) worker.detach(); // StopBackups wasn't reached (a crash on the way out)
    }
};
Service& service() {
    static Service s;
    return s;
}

long long now() { return static_cast<long long>(std::time(nullptr)); }

void setProblem(const std::string& why) {
    Service& s = service();
    const std::lock_guard lock(s.mutex);
    if (s.problem.empty() != why.empty())
        dnd::log::warning(why.empty() ? "Backups work again" : "Backups stopped: " + why);
    s.problem = why;
}

bool ensureOpen(std::string* error = nullptr) {
    Service& s = service();
    static std::mutex opening;
    const std::lock_guard one(opening);
    std::string dir;
    bool own = false;
    {
        const std::lock_guard lock(s.mutex);
        dir = s.dir, own = s.ownDir;
    }
    if (dir.empty()) {
        if (error) *error = "the app is still starting";
        return false;
    }
    std::error_code ec;
    if (s.store.isOpen() && s.store.dir() == dir && fs::exists(fs::u8path(dir) / dnd::kBackupMark, ec)) return true;
    return s.store.open(dir, !own, error);
}

void addJob(std::function<void()> job) {
    Service& s = service();
    {
        const std::lock_guard lock(s.mutex);
        if (s.stop) return;
        s.jobs.push_back(std::move(job));
    }
    s.wake.notify_one();
}

void work() {
    Service& s = service();
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(s.mutex);
            s.wake.wait(lock, [&] { return s.stop || !s.jobs.empty(); });
            if (s.jobs.empty()) return;
            job = std::move(s.jobs.front());
            s.jobs.pop_front();
        }
        try {
            job();
        } catch (const std::exception& e) {
            setProblem(e.what());
        }
    }
}

void prune() { // on the worker
    Service& s = service();
    std::uint64_t limit = 0;
    {
        const std::lock_guard lock(s.mutex);
        limit = s.limit;
    }
    std::set<std::string> pinned; // what "Undo import" needs
    if (const auto text = dnd::readFile(dnd::userFile("last-import.json")))
        if (const auto record = dnd::importRecordFromJson(*text))
            for (const auto& f : record->files)
                if (!f.backup.empty()) pinned.insert(f.backup);
    s.store.prune(now(), limit, pinned);
}

// A file's name in the backups; "" for one that isn't backed up.
std::string nameOf(const std::string& path, const std::string& vault, const std::string& config) {
    if (const std::string rel = dnd::placeInVault(path, vault); !rel.empty())
        return dnd::safeBundlePath(rel) ? "vault/" + rel : "";
    const std::string rel = dnd::placeInVault(path, config);
    return rel == "settings.conf" || dnd::isMovableAppFile(rel) ? "app/" + rel : "";
}

// Before every save, on whichever thread it runs.
void beforeChange(const std::string& path, const std::string* content, dnd::FileChange change, const std::string& why) {
    Service& s = service();
    std::string vault, name;
    {
        const std::lock_guard lock(s.mutex);
        name = nameOf(path, s.vault, s.config);
        vault = s.vault;
    }
    if (name.empty()) return;
    const auto hash = std::hash<std::string>{};
    auto before = dnd::readFile(path);
    const std::size_t written = content ? hash(*content) : 0;
    dnd::BackupVersion v;
    bool sure = change != dnd::FileChange::Write || !why.empty();
    {
        const std::lock_guard lock(s.mutex);
        Service::Seen& seen = s.files[path];
        const bool elsewhere = before && seen.wrote && seen.written != hash(*before);
        seen.wrote = content != nullptr;
        seen.written = written;
        if (!before || before->empty() || (content && *before == *content)) return;
        if (name == dnd::kSettingsBackup) {
            before = dnd::settingsForBackup(*before);
            if (content && dnd::settingsForBackup(*content) == *before) return;
        }
        v.time = now();
        if (!sure && !dnd::shouldKeepVersion(seen.kept, v.time, elsewhere)) return;
        sure = sure || elsewhere || seen.kept != 0; // else a version from before a restart may be recent enough
        seen.kept = v.time;
    }
    if (dnd::startsWith(name, "vault/")) v.vault = vault;
    v.file = std::move(name);
    v.why = !why.empty()                        ? why
            : change == dnd::FileChange::Remove ? "delete"
            : change == dnd::FileChange::Rename ? "rename"
                                                : "";
    v.saved = dnd::savedTime(path);
    addJob([v = std::move(v), data = std::move(*before), sure, path] {
        Service& st = service();
        std::string error;
        const auto failed = [&] {
            setProblem(error);
            const std::lock_guard lock(st.mutex);
            st.files[path].kept = 0; // nothing was kept: the next save tries again
        };
        if (!ensureOpen(&error)) return failed();
        if (!sure && !dnd::shouldKeepVersion(st.store.lastKept(v.vault, v.file), v.time, false)) return;
        if (!st.store.keep(v, data, &error)) return failed();
        setProblem("");
        std::uint64_t limit = 0;
        {
            const std::lock_guard lock(st.mutex);
            limit = st.limit;
        }
        if (limit && st.store.used() > limit) prune();
    });
}

void takeSnapshot(bool byHand) {
    Service& s = service();
    ++s.busy;
    const std::string vault = campaigns().vaultConnected() ? settings().vaultPath : "";
    addJob([vault, sources = BackupSourcesNow(), byHand] {
        Service& st = service();
        std::string error;
        const bool ok = ensureOpen(&error) && st.store.snapshot(vault, sources, now(), byHand, &error);
        setProblem(ok ? "" : error);
        if (ok) prune();
        --st.busy;
    });
}

} // namespace

dnd::BackupStore& backupStore() { return service().store; }

std::string BackupDir() { return settings().backupDir.empty() ? dnd::userFile("backups") : settings().backupDir; }

std::string BackupProblem() {
    Service& s = service();
    const std::lock_guard lock(s.mutex);
    return s.problem;
}

bool BackupBusy() { return service().busy > 0; }
void TakeSnapshotNow() { takeSnapshot(true); }
void PruneBackups() {
    addJob([] {
        if (ensureOpen()) prune();
    });
}

std::vector<dnd::BackupSource> BackupSourcesNow() {
    const bool vault = campaigns().vaultConnected() && vaultStore().ready();
    return dnd::backupSources(vault ? &vaultStore().index() : nullptr, campaigns().campaignFolders,
                              dnd::userConfigDir());
}

std::string BackupNow(const std::string& path, const std::string& data, const std::string& why, std::string* error,
                      const std::string& vault) {
    Service& s = service();
    dnd::BackupVersion v;
    {
        const std::lock_guard lock(s.mutex);
        const std::string& root = vault.empty() ? s.vault : vault;
        v.file = nameOf(path, root, s.config);
        if (dnd::startsWith(v.file, "vault/")) v.vault = root;
    }
    if (v.file.empty()) {
        if (error) *error = "it isn't a file of the vault";
        return "";
    }
    v.why = why;
    v.time = now();
    v.saved = dnd::savedTime(path);
    if (!ensureOpen(error) || !s.store.keep(v, data, error)) return "";
    return dnd::sha256(data);
}

void MoveBackups(const std::string& folder) {
    Service& s = service();
    ++s.busy;
    addJob([folder] {
        Service& st = service();
        std::string error;
        const std::string to = folder.empty() ? dnd::userFile("backups") : folder;
        ensureOpen(); // when the old folder is gone, the new one simply starts
        const bool ok = st.store.isOpen() ? st.store.moveTo(to, &error) : st.store.open(to, true, &error);
        {
            const std::lock_guard lock(st.mutex);
            st.moved = true;
            st.movedTo = ok ? folder : "\n" + error;
            if (ok) st.dir = to, st.ownDir = !folder.empty();
        }
        if (ok) setProblem("");
        --st.busy;
    });
}

void BackupsTick() {
    Service& s = service();
    static bool started = false;
    static std::string told;
    const std::string vault = campaigns().vaultConnected() ? settings().vaultPath : "";
    std::string problem, movedTo;
    bool moved = false;
    {
        const std::lock_guard lock(s.mutex);
        s.vault = vault;
        s.config = dnd::userConfigDir();
        if ((!s.busy && !s.moved) || !started) s.dir = BackupDir(), s.ownDir = !settings().backupDir.empty();
        s.limit = static_cast<std::uint64_t>(settings().backupLimitMb) * 1024 * 1024;
        problem = s.problem;
        std::swap(moved, s.moved);
        movedTo = s.movedTo;
    }
    if (IsScreenshotMode()) { // only looks at what's there
        if (!started) s.store.open(BackupDir(), false);
        started = true;
        return;
    }
    if (!started) {
        started = true;
        dnd::setFileKeeper(beforeChange);
        s.worker = std::thread(work);
    }
    if (moved) {
        if (!movedTo.empty() && movedTo[0] == '\n')
            Toast("Couldn't move the backups: " + movedTo.substr(1) + ". They stay where they were.", ToastKind::Error);
        else {
            settings().backupDir = movedTo;
            saveSettings();
            Toast("The backups are in " + BackupDir() + " now", ToastKind::Success);
        }
    }
    if (problem.empty() != told.empty()) {
        if (problem.empty())
            Toast("Backups work again", ToastKind::Success);
        else
            Toast("Backups stopped: " + problem + ". Your files are still saved.", ToastKind::Warning);
        told = problem;
    }

    // The daily snapshot: once the vault is read, and again when the date changes while the app is open.
    static double nextLook = 0;
    if (ImGui::GetTime() < nextLook || s.busy) return;
    nextLook = ImGui::GetTime() + 2;
    if (!vault.empty() && (!vaultStore().ready() || vaultStore().root() != vault)) return;
    campaigns().ensureOpened();
    static std::string done; // the vault and day of the last one
    const std::string key = vault + "\n" + dnd::todayDate();
    if (done == key && problem.empty()) return;
    nextLook = ImGui::GetTime() + 60; // a failed one is tried again in a minute
    if (!s.store.isOpen() && problem.empty()) {
        addJob([] {
            std::string error;
            if (!ensureOpen(&error)) setProblem(error);
        });
        nextLook = ImGui::GetTime() + 1;
        return;
    }
    const long long last = s.store.lastSnapshot(vault);
    if (!last || dnd::localTimeText("%Y-%m-%d", static_cast<std::time_t>(last)) != dnd::todayDate() || !problem.empty())
        takeSnapshot(false);
    done = key;
}

void StopBackups() {
    Service& s = service();
    dnd::setFileKeeper(nullptr);
    {
        const std::lock_guard lock(s.mutex);
        s.stop = true;
    }
    s.wake.notify_all();
    if (s.worker.joinable()) s.worker.join();
}

} // namespace MyApp
