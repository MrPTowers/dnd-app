#include "ui/application.h"

#include "core/rng.h"

#include <imgui.h>

namespace MyApp {

namespace {

// One entry per tool window: menu label + visibility flag.
struct ToolToggle {
    const char* label;
    bool open;
};

struct AppState {
    dnd::Rng rng;
    bool showHome = true;
};

AppState& state() {
    static AppState s;
    return s;
}

void RenderMenuBar(AppState& app) {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Tools")) {
        ImGui::MenuItem("Home", nullptr, &app.showHome);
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

void RenderUI() {
    AppState& app = state();
    RenderMenuBar(app);
    ImGui::DockSpaceOverViewport();

    if (app.showHome) RenderHomeWindow(&app.showHome);
}

} // namespace MyApp
