#include "ui/autosave.h"

#include "core/log.h"
#include "core/session.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/history.h"
#include "ui/tools.h"

#include <imgui.h>

#include <string>

namespace MyApp {

namespace {
std::string g_lastSaved;     // JSON last written, to skip identical saves
double g_lastCheck = -100.0; // ImGui time of the last change check
constexpr double kInterval = 2.0;

std::string sessionPath() { return dnd::userFile("session.json"); }

std::string currentJson() {
    dnd::SessionState state;
    for (const HistoryEntry& e : History())
        state.history.push_back({e.time, e.icon, e.tool, e.text, e.pageId, e.hidden});
    state.encounter = CurrentEncounter();
    return dnd::sessionToJson(state);
}
} // namespace

void LoadSession() {
    const auto text = dnd::readFile(sessionPath());
    if (!text) return;
    const auto state = dnd::sessionFromJson(*text);
    if (!state) {
        dnd::log::warning("Couldn't read " + sessionPath() + "; starting with an empty session");
        return;
    }
    std::deque<HistoryEntry> history;
    for (const auto& h : state->history)
        history.push_back({h.time, h.icon, h.tool, h.text, h.pageId, h.hidden, "", ""});
    RestoreHistory(std::move(history));
    CurrentEncounter() = state->encounter;
    g_lastSaved = currentJson();
    dnd::log::info("Restored session: " + std::to_string(state->history.size()) + " history entries, " +
                   std::to_string(state->encounter.combatants().size()) + " combatants");
}

void SaveSessionNow() {
    const std::string json = currentJson();
    if (json == g_lastSaved) return;
    std::string error;
    if (dnd::writeFileAtomic(sessionPath(), json, &error))
        g_lastSaved = json;
    else
        dnd::log::error("Autosave failed: " + error);
}

void AutosaveTick() {
    const double now = ImGui::GetTime();
    if (now - g_lastCheck < kInterval) return;
    g_lastCheck = now;
    SaveSessionNow();
}

} // namespace MyApp
