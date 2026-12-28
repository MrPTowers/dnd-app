// Permanent IDs for a world's notes: the window that gives them the first time, notes made since then getting theirs
// when left alone for a while, and what this computer remembers of where each note was (core/note_ids.h).

#include "ui/note_ids.h"

#include "core/clock.h"
#include "core/note_ids.h"
#include "core/reorganize.h"
#include "core/rng.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/application.h"
#include "ui/setup_window.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tour.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_settings.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <future>
#include <map>
#include <string>
#include <utility>

namespace MyApp {

namespace {

const char* kTitle = "Note IDs";

struct Waiting { // a note without an ID, since when it's been like this
    dnd::FileStamp stamp;
    double since = 0.0;
};

struct IdState {
    ~IdState() { work.stop = true; } // before the running job is waited for

    std::string root = "\x01";
    dnd::NoteIdMemory memory;
    int generation = -1;

    std::string scopeWorld; // the world the rest is about
    std::map<std::string, Waiting> waiting;
    double looked = -1e9;

    // The window
    bool ask = false, offered = false, planned = false, finished = false, obsidian = false;
    dnd::NoteIdPlan plan;
    dnd::NoteIdResult result;

    dnd::Rng rng;
    dnd::NoteIdWork work;
    std::future<dnd::NoteIdResult> job;
    bool first = false; // the job is the window's
    std::string jobRoot, jobWorld;
};
IdState& state() {
    static IdState s;
    return s;
}

double waitSeconds() {
    static const double wait = [] {
        const char* set = std::getenv("DND_NOTE_ID_WAIT"); // tests: don't wait so long
        return set ? std::atof(set) : 180.0;
    }();
    return wait;
}

std::string memoryPath(const IdState& s) { return dnd::userFile(dnd::noteIdMemoryFile(s.root)); }
void remember(const IdState& s) { dnd::writeFileAtomic(memoryPath(s), dnd::serializeNoteIdMemory(s.memory)); }

std::string counted(std::size_t n, const char* one, const char* more) {
    return std::to_string(n) + " " + (n == 1 ? one : more);
}

std::string backupFolder() {
    return dnd::userFile("vault-backups") + "/note-ids-" + dnd::localTimeText("%Y-%m-%d_%H%M%S");
}

void start(IdState& s, std::vector<std::string> paths, bool first) {
    std::vector<std::string> taken;
    for (const auto& n : vaultStore().index().notes())
        if (!n.id.empty()) taken.push_back(n.id);
    s.work.done = 0;
    s.work.stop = false;
    s.first = first;
    s.jobRoot = s.root;
    s.jobWorld = CurrentWorldFolder();
    s.job = std::async(std::launch::async, [&s, root = s.root, paths = std::move(paths), taken = std::move(taken),
                                            backup = backupFolder()] {
        return dnd::giveNoteIds(root, paths, taken, backup, s.rng, s.work);
    });
}

void takeResult(IdState& s) {
    if (!s.job.valid() || s.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    dnd::NoteIdResult result = s.job.get();
    if (result.given > 0) vaultStore().refreshSoon();
    if (!s.first) return;
    s.result = std::move(result);
    s.planned = false;
    s.finished = !s.work.stop || !s.result.error.empty();
    if (!s.result.error.empty() || s.work.stop) return;
    if (s.jobRoot != s.root || s.jobWorld != CurrentWorldFolder()) return; // another vault meanwhile
    dnd::WorldSettings world = CurrentWorldSettings();
    world.noteIds = true;
    SaveWorldSettings(world);
}

bool putOff(const IdState& s) {
    const auto& later = s.memory.later;
    return std::find(later.begin(), later.end(), s.scopeWorld) != later.end();
}

// Notes made since, once nobody has written in them for a while.
void giveLaterNotes(IdState& s) {
    const double now = ImGui::GetTime();
    if (now - s.looked < std::min(15.0, waitSeconds())) return;
    s.looked = now;
    const dnd::VaultIndex& vault = vaultStore().index();
    std::map<std::string, Waiting> waiting;
    std::vector<std::string> due;
    for (const auto& path : dnd::planNoteIds(vault, CurrentWorldScope(), s.memory.known).give) {
        const dnd::VaultNote* note = vault.find(path);
        if (!note) continue;
        const auto was = s.waiting.find(path);
        const Waiting w =
            was != s.waiting.end() && was->second.stamp == note->stamp ? was->second : Waiting{note->stamp, now};
        if (now - w.since >= waitSeconds())
            due.push_back(path);
        else
            waiting[path] = w;
    }
    s.waiting = std::move(waiting);
    if (!due.empty()) start(s, std::move(due), false);
}

} // namespace

const dnd::KnownNotes& KnownVaultNotes() { return state().memory.known; }

void KeepNoteId(const std::string& id, const std::string& path) {
    IdState& s = state();
    s.memory.known[id] = {path, {}};
    remember(s);
    s.generation = -1;
}

bool WorldHasNoteIds() { return CurrentWorldSettings().noteIds; }

void OpenNoteIdsWindow() { state().ask = true; }

void NoteIdsTick() {
    IdState& s = state();
    takeResult(s);
    const VaultStore& store = vaultStore();
    if (!store.ready()) return;
    if (s.root != store.root()) {
        s.root = store.root();
        s.memory = dnd::parseNoteIdMemory(dnd::readFile(memoryPath(s)).value_or(""));
        s.generation = -1;
        s.waiting.clear();
        s.offered = false;
    }
    if (const std::string world = CurrentWorldFolder(); s.scopeWorld != world) {
        s.scopeWorld = world;
        s.waiting.clear();
        s.offered = false;
    }
    if (store.busy() || s.job.valid()) return;
    if (s.generation != store.index().generation()) {
        s.generation = store.index().generation();
        if (dnd::learnKnownNotes(store.index(), s.memory.known)) remember(s);
    }
    if (WorldHasNoteIds()) {
        giveLaterNotes(s);
    } else if (!s.offered && !IsScreenshotMode() && !SetupOpen() && !TourOpen() && !putOff(s) &&
               (!s.scopeWorld.empty() || CurrentWorldScope().worlds.empty()) && // else: once a campaign is open
               !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
        s.offered = true;
        s.ask = !dnd::planNoteIds(store.index(), CurrentWorldScope(), s.memory.known).give.empty();
    }
}

namespace {

void line(const char* icon, const std::string& text) {
    const float x = ImGui::GetCursorPosX() + ImGui::GetFontSize() * 1.8f;
    ImGui::TextColored(palette().accent, "%s", icon);
    ImGui::SameLine(x);
    ui::WrapText(palette().text, text);
}

void drawPlan(IdState& s) {
    const Palette& p = palette();
    if (!s.planned && !vaultStore().busy()) {
        s.plan = dnd::planNoteIds(vaultStore().index(), CurrentWorldScope(), s.memory.known);
        s.planned = true;
    }
    const std::string world = s.scopeWorld.empty() ? "this vault" : s.scopeWorld;
    const std::size_t n = s.plan.give.size();
    ui::WrapText(p.text,
                 "Each note in " + world +
                     " can get a permanent ID. With it your maps still find a note after you rename or move it, "
                     "in Obsidian too.");
    ImGui::Spacing();
    line(ICON_FA_TAG, counted(n, "note gets", "notes get") +
                          " one more property, like \"dnd-id: k7m2q9x4\". Nothing else in them changes.");
    line(ICON_FA_BOX_ARCHIVE, "Each one is copied to a backup folder on this computer first.");
    line(ICON_FA_CLOCK, "Their modified date changes this once. Notes you make later get an ID by themselves, a few "
                        "minutes after you stop writing in them.");
    line(ICON_FA_FOLDER, "Templates and the DnD Toolbox folders are left out.");
    if (!s.plan.cannot.empty()) {
        line(ICON_FA_TRIANGLE_EXCLAMATION,
             counted(s.plan.cannot.size(), "note is", "notes are") +
                 " left alone, because the properties at the top can't be read. Links go by name there, as now.");
        const float row = ImGui::GetTextLineHeightWithSpacing();
        const float rows = static_cast<float>(std::min<std::size_t>(s.plan.cannot.size(), 4));
        ui::BeginPanel("cannot", ImVec2(0, row * rows + ImGui::GetStyle().WindowPadding.y * 2));
        for (const auto& path : s.plan.cannot) ui::FitTextColored(p.textMuted, path);
        ui::EndPanel();
    }
    ImGui::Spacing();
    if (s.obsidian)
        ui::WrapText(p.warning, "Obsidian is open. Let it finish syncing first, and don't type in a note until "
                                "this is done.");
    else
        ui::WrapText(p.textMuted, "If you sync this vault, let that finish first.");
    ImGui::Spacing();
    ImGui::BeginDisabled(!s.planned || n == 0 || s.job.valid());
    const std::string give = ICON_FA_TAG "  Give " + counted(n, "note an ID", "notes an ID");
    if (ui::PrimaryButton(give.c_str())) start(s, s.plan.give, true);
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth("Not now"));
    if (ui::Button("Not now") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        if (!putOff(s)) {
            s.memory.later.push_back(s.scopeWorld);
            remember(s);
        }
        ImGui::CloseCurrentPopup();
    }
    ui::Tooltip("You can still do it later, in Settings > Vault health");
}

void drawRunning(IdState& s) {
    const std::size_t all = s.plan.give.size();
    const int done = s.work.done;
    ui::WrapText(palette().text, "Giving the notes their IDs...");
    const std::string text = std::to_string(done) + " of " + std::to_string(all);
    ImGui::ProgressBar(static_cast<float>(done) / static_cast<float>(std::max<std::size_t>(all, 1)),
                       ImVec2(-FLT_MIN, 0), text.c_str());
    ImGui::Spacing();
    ImGui::BeginDisabled(s.work.stop);
    if (ui::Button("Stop")) s.work.stop = true;
    ImGui::EndDisabled();
    ui::Tooltip("Notes that have their ID keep it. You can go on later.");
}

void drawFinished(IdState& s) {
    const Palette& p = palette();
    if (!s.result.error.empty()) {
        ui::WrapText(p.danger, s.result.error);
        ui::WrapText(p.textMuted, counted(static_cast<std::size_t>(s.result.given), "note", "notes") +
                                      " got an ID before that. You can go on later.");
    } else {
        ui::WrapText(p.success, ICON_FA_CIRCLE_CHECK "  " + counted(static_cast<std::size_t>(s.result.given),
                                                                    "note has its ID.", "notes have their IDs."));
        if (!s.result.skipped.empty())
            ui::WrapText(p.textMuted, counted(s.result.skipped.size(), "note was", "notes were") +
                                          " changed at the same moment, and will get an ID in a few minutes.");
    }
    ImGui::Spacing();
    if (ui::PrimaryButton("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
}

} // namespace

void DrawNoteIdsWindow() {
    IdState& s = state();
    if (s.ask && vaultStore().ready() && !(s.job.valid() && !s.first)) {
        s.ask = s.planned = s.finished = false;
        s.obsidian = dnd::isObsidianRunning();
        auto& later = s.memory.later;
        later.erase(std::remove(later.begin(), later.end(), s.scopeWorld), later.end());
        ImGui::OpenPopup(kTitle);
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    const float width = std::min(vp->WorkSize.x * 0.9f, ImGui::GetFontSize() * 34);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, vp->WorkSize.y * 0.9f));
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (s.job.valid() && s.first)
        drawRunning(s);
    else if (s.finished)
        drawFinished(s);
    else
        drawPlan(s);
    ImGui::EndPopup();
}

} // namespace MyApp
