#pragma once

// The app shell's shared pieces. application.cpp holds the pages and draws the frame of the app;
// application_chrome.cpp draws the sidebar and the top bar (with back / forward), application_frame.cpp the window
// frame the app draws when it replaces the system one.

#include "core/rng.h"
#include "ui/tools.h"

#include <imgui.h>

#include <string>
#include <vector>

namespace MyApp {

// Fullscreen is owned by main.cpp (it needs the GLFW window); the UI only asks for it.
void RequestFullscreenToggle();
bool IsFullscreen();
// True while the app draws its own title bar and border instead of the system frame.
bool CustomFrameActive();

namespace app {

struct Page {
    const char* id;
    const char* icon;
    const char* label;
    const char* subtitle;
    void (*draw)(ToolContext&);
    bool poppable = true;     // can be opened in its own window
    bool poppedOut = false;   // currently shown in its own window
    bool inWorkspace = false; // shown as a docked window in workspace mode
    bool hidden = false;      // not listed in the sidebar (developer pages)
    int focusTab = 0;         // frames left to bring its workspace tab to the front (a new tab needs a couple)
    bool quickTool = false;   // a tab on the Quick Tools page (its own workspace tab in workspace mode)
                              // Keep these last: pages use positional initializers.
};

struct AppState {
    dnd::Rng rng;
    std::vector<Page> pages;
    Page settingsPage;
    std::string current = "home";
    bool workspace = false;
    bool resetWorkspaceLayout = false;
    float dpiScale = 1.0f;
    bool runDemo = false;
    bool selectQuickTab = true; // bring settings().quickToolsTab to the front on the Quick Tools page
};

inline constexpr ImGuiWindowFlags kHostFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                                               ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

bool listedInSidebar(const AppState& app, const Page& page);
Page* findPage(const std::string& id);
ImU32 col(const ImVec4& c);
void goTo(AppState& app, const char* id);
std::string helpTopic(const AppState& app);
bool SidebarCollapsed(); // to icons: a setting, and by itself in a window too narrow for the names
void ToggleSidebar();
void DrawSidebar(AppState& app, const ImVec2& pos, const ImVec2& size);
int& openPlayerViewControls();
void goBack(AppState& app);
void goForward(AppState& app);
void recordPlace(const AppState& app);
void DrawTopBar(AppState& app, Page* page);
void DrawTitleBar(const ImVec2& pos, const ImVec2& size);
void HandleEdgeResize(const ImGuiViewport* vp);
void DrawWindowBorder(const ImGuiViewport* vp);

} // namespace app

} // namespace MyApp
