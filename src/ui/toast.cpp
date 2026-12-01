#include "ui/toast.h"

#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <deque>
#include <string>

namespace MyApp {

namespace {
struct ToastEntry {
    int id;
    std::string message;
    ToastKind kind;
    std::function<void()> action;
    std::string actionLabel;
    double created;
};

std::deque<ToastEntry>& toasts() {
    static std::deque<ToastEntry> list;
    return list;
}

constexpr double kLifetime = 4.0;       // seconds a toast stays visible
constexpr double kLifetimeAction = 7.0; // toasts with an action (undo) stay longer
constexpr double kFade = 0.4;
constexpr std::size_t kMaxToasts = 4;

const char* iconFor(ToastKind kind) {
    switch (kind) {
    case ToastKind::Success: return ICON_FA_CIRCLE_CHECK;
    case ToastKind::Warning: return ICON_FA_TRIANGLE_EXCLAMATION;
    case ToastKind::Error: return ICON_FA_CIRCLE_XMARK;
    default: return ICON_FA_CIRCLE_INFO;
    }
}

ImVec4 colorFor(ToastKind kind) {
    const Palette& p = palette();
    switch (kind) {
    case ToastKind::Success: return p.success;
    case ToastKind::Warning: return p.warning;
    case ToastKind::Error: return p.danger;
    default: return p.info;
    }
}
} // namespace

void Toast(const std::string& message, ToastKind kind, std::function<void()> action, const std::string& actionLabel) {
    static int nextId = 1;
    auto& list = toasts();
    list.push_back({nextId++, message, kind, std::move(action), actionLabel, ImGui::GetTime()});
    while (list.size() > kMaxToasts) list.pop_front();
}

void DrawToasts() {
    auto& list = toasts();
    const double now = ImGui::GetTime();
    while (!list.empty()) {
        const ToastEntry& t = list.front();
        if (now - t.created < (t.action ? kLifetimeAction : kLifetime)) break;
        list.pop_front();
    }
    if (list.empty()) return;

    const Palette& p = palette();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float margin = ImGui::GetFontSize() * 1.2f;
    float y = vp->WorkPos.y + vp->WorkSize.y - margin * 2.0f; // stay above the status bar

    for (auto it = list.rbegin(); it != list.rend();) {
        ToastEntry& t = *it;
        const double age = now - t.created, life = t.action ? kLifetimeAction : kLifetime;
        const float alpha = static_cast<float>(std::min({1.0, age / 0.15, (life - age) / kFade}));

        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - margin, y), ImGuiCond_Always,
                                ImVec2(1.0f, 1.0f));
        ImGui::SetNextWindowViewport(vp->ID);
        ImGui::SetNextWindowBgAlpha(0.97f * alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, p.surfaceRaised);
        ImGui::PushStyleColor(ImGuiCol_Border, ui::WithAlpha(colorFor(t.kind), 0.6f));
        const std::string name = "##toast" + std::to_string(t.id);
        ImGui::Begin(name.c_str(), nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove);
        ImGui::TextColored(colorFor(t.kind), "%s", iconFor(t.kind));
        ImGui::SameLine();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
        ImGui::TextUnformatted(t.message.c_str());
        ImGui::PopTextWrapPos();
        bool remove = false;
        if (t.action) {
            ImGui::SameLine();
            if (ImGui::SmallButton(t.actionLabel.c_str())) {
                t.action();
                remove = true;
            }
        }
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) remove = true;
        y -= ImGui::GetWindowHeight() + 8.0f;
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);

        if (remove)
            it = decltype(it)(list.erase(std::next(it).base()));
        else
            ++it;
    }
}

} // namespace MyApp
