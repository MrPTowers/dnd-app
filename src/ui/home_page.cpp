#include "ui/tools.h"

#include <imgui.h>

namespace MyApp {

void DrawHomePage(ToolContext&) {
    ImGui::TextWrapped("Pick a tool from the sidebar. Use the pop-out button in the top bar to open a "
                       "tool in its own window, or switch to Workspace mode to dock several tools side by side.");
}

} // namespace MyApp
