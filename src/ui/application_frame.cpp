// The window frame: fullscreen requests, and the title bar, edge resizing and border the app draws when it replaces the
// system frame.

#include "ui/application.h"
#include "ui/application_internal.h"
#include "ui/cloud_sync.h"
#include "ui/internet_share.h"
#include "ui/shortcuts.h"
#include "ui/symbiote.h"

#include "core/nav_history.h"
#include "core/rng.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/app_update.h"
#include "ui/autosave.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder API

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#ifndef DND_APP_VERSION
#define DND_APP_VERSION "dev"
#endif

namespace MyApp {

namespace {
bool g_fullscreenRequested = false;
bool g_fullscreen = false;
} // namespace

void RequestFullscreenToggle() { g_fullscreenRequested = true; }
bool ConsumeFullscreenRequest() { return std::exchange(g_fullscreenRequested, false); }
void SetFullscreenActive(bool active) { g_fullscreen = active; }
bool IsFullscreen() { return g_fullscreen; }

namespace app {
WindowControls g_window;
bool g_customFrame = false;

constexpr float kResizeBorder = 6.0f;

// Title bar drawn by the app when the system frame is replaced (e.g. under WSLg).
void DrawTitleBar(const ImVec2& pos, const ImVec2& size) {
    const Palette& p = palette();
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::Begin("##titlebar", nullptr, kHostFlags);

    const float h = size.y;
    const float buttonW = h * 1.45f;
    const bool maximized = g_window.isMaximized && g_window.isMaximized();

    // Drag area: everything left of the buttons.
    ImGui::SetCursorPos(ImVec2(0, 0));
    ImGui::InvisibleButton("##drag", ImVec2(size.x - buttonW * 3, h));
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (g_window.toggleMaximize) g_window.toggleMaximize();
    } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
        if (g_window.beginMove) g_window.beginMove();
        // The window manager now owns the drag and we won't see the button release.
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float textY = pos.y + (h - ImGui::GetFontSize()) * 0.5f;
    dl->AddText(ImVec2(pos.x + 12.0f, textY), ImGui::GetColorU32(p.accent), ICON_FA_DICE_D20);
    ImGui::PushFont(fonts().heading, ImGui::GetStyle().FontSizeBase * 0.95f);
    dl->AddText(ImVec2(pos.x + 12.0f + ImGui::GetFontSize() * 1.9f, pos.y + (h - ImGui::GetFontSize()) * 0.5f),
                ImGui::GetColorU32(p.textMuted), "DnD Toolbox");
    ImGui::PopFont();

    // Minimize / maximize / close.
    auto button = [&](const char* id, const char* icon, const ImVec4& hoverColor, const ImVec4& hoverText) {
        ImGui::SameLine();
        const ImVec2 bpos = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton(id, ImVec2(buttonW, h));
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) dl->AddRectFilled(bpos, ImVec2(bpos.x + buttonW, bpos.y + h), ImGui::GetColorU32(hoverColor));
        const ImVec2 ts = ImGui::CalcTextSize(icon);
        dl->AddText(ImVec2(bpos.x + (buttonW - ts.x) * 0.5f, bpos.y + (h - ts.y) * 0.5f),
                    ImGui::GetColorU32(hovered ? hoverText : p.textMuted), icon);
        return clicked;
    };
    if (button("##min", ICON_FA_MINUS, p.surfaceHover, p.text) && g_window.minimize) g_window.minimize();
    if (button("##max", maximized ? ICON_FA_WINDOW_RESTORE : ICON_FA_WINDOW_MAXIMIZE, p.surfaceHover, p.text) &&
        g_window.toggleMaximize)
        g_window.toggleMaximize();
    if (button("##close", ICON_FA_XMARK, ImVec4(0.77f, 0.17f, 0.11f, 1.0f), ImVec4(1, 1, 1, 1)) && g_window.close)
        g_window.close();

    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor();
}

// Resize from the window edges when the app draws its own frame.
void HandleEdgeResize(const ImGuiViewport* vp) {
    if (!g_window.beginResize || (g_window.isMaximized && g_window.isMaximized()) || IsFullscreen()) return;
    if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) || ImGui::IsAnyItemActive()) return;
    const ImVec2 m = ImGui::GetIO().MousePos;
    const ImVec2 a = vp->Pos, b(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    if (m.x < a.x || m.y < a.y || m.x > b.x || m.y > b.y) return;
    const float border = kResizeBorder, corner = kResizeBorder * 3;
    const bool left = m.x<a.x + border, right = m.x> b.x - border;
    const bool top = m.y<a.y + border, bottom = m.y> b.y - border;
    const bool nearLeft = m.x<a.x + corner, nearRight = m.x> b.x - corner;
    const bool nearTop = m.y<a.y + corner, nearBottom = m.y> b.y - corner;
    ResizeEdge edge = ResizeEdge::None;
    if ((top && nearLeft) || (left && nearTop))
        edge = ResizeEdge::TopLeft;
    else if ((top && nearRight) || (right && nearTop))
        edge = ResizeEdge::TopRight;
    else if ((bottom && nearLeft) || (left && nearBottom))
        edge = ResizeEdge::BottomLeft;
    else if ((bottom && nearRight) || (right && nearBottom))
        edge = ResizeEdge::BottomRight;
    else if (top)
        edge = ResizeEdge::Top;
    else if (bottom)
        edge = ResizeEdge::Bottom;
    else if (left)
        edge = ResizeEdge::Left;
    else if (right)
        edge = ResizeEdge::Right;
    if (edge == ResizeEdge::None) return;

    switch (edge) {
    case ResizeEdge::Left:
    case ResizeEdge::Right: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); break;
    case ResizeEdge::Top:
    case ResizeEdge::Bottom: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS); break;
    case ResizeEdge::TopLeft:
    case ResizeEdge::BottomRight: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE); break;
    default: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW); break;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        g_window.beginResize(static_cast<int>(edge));
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    }
}

// Thin themed border around the window (the system frame is gone).
void DrawWindowBorder(const ImGuiViewport* vp) {
    if ((g_window.isMaximized && g_window.isMaximized()) || IsFullscreen()) return;
    ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp))
        ->AddRect(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                  ImGui::GetColorU32(ui::WithAlpha(palette().accent, 0.45f)), 0.0f, 0, 1.0f);
}
} // namespace app

using namespace app;

void SetWindowControls(WindowControls controls) { g_window = std::move(controls); }
void RequestQuit() {
    if (g_window.close) g_window.close();
}
bool CustomFrameActive() { return g_customFrame; }
void SetCustomFrameActive(bool active) { g_customFrame = active; }
void RequestCustomFrame(bool custom) {
    if (g_window.setCustomFrame) g_window.setCustomFrame(custom);
}

bool WantsCustomFrame(int frameStyle) {
    // Automatic = the system frame everywhere: on Windows it's themed through DWM; under WSLg
    // a frameless window gets mouse input shifted by WSLg's hidden window margin, so the
    // app-drawn title bar is only used when chosen explicitly.
    return frameStyle == 1;
}

} // namespace MyApp
