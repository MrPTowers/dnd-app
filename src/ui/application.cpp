#include "ui/application.h"

#include "core/rng.h"
#include "ui/tools.h"

#include <imgui.h>

namespace MyApp {

namespace {

// One entry per tool window: menu label, visibility flag and render function.
struct Tool {
    const char* label;
    bool open;
    void (*render)(bool* open, dnd::Rng& rng);
};

struct AppState {
    dnd::Rng rng;
    bool showHome = true;
    Tool tools[7] = {
        {"DC Randomizer", true, RenderDCWindow},
        {"Ability Score Generator", true, RenderAbilityScoreWindow},
        {"Spell Randomizer", true, RenderSpellWindow},
        {"Name Generator", false, RenderNameWindow},
        {"Encounter Tracker", false, RenderEncounterWindow},
        {"Loot Generator", false, RenderLootWindow},
        {"5etools Data", false, RenderFiveToolsWindow},
    };
};

AppState& state() {
    static AppState s;
    return s;
}

float g_dpiScale = 1.0f;

void RenderMenuBar(AppState& app) {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Tools")) {
        ImGui::MenuItem("Home", nullptr, &app.showHome);
        ImGui::Separator();
        for (Tool& tool : app.tools) ImGui::MenuItem(tool.label, nullptr, &tool.open);
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void RenderHomeWindow(bool* open) {
    if (!ImGui::Begin("Home", open)) {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted("Welcome to the DnD App!");
    ImGui::Separator();
    ImGui::TextWrapped("Open a tool from the Tools menu. Every tool is a window you can "
                       "dock, undock, or drag outside the main window.");
    ImGui::End();
}

} // namespace

void Configure(const LaunchOptions& options, float dpiScale) {
    g_dpiScale = dpiScale;
    if (options.openAllTools)
        for (Tool& tool : state().tools) tool.open = true;
}

void RenderUI() {
    AppState& app = state();
    RenderMenuBar(app);
    ImGui::DockSpaceOverViewport();

    if (app.showHome) RenderHomeWindow(&app.showHome);
    for (Tool& tool : app.tools)
        if (tool.open) tool.render(&tool.open, app.rng);
}

} // namespace MyApp
