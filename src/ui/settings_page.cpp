#include "ui/app_state.h"
#include "ui/theme.h"
#include "ui/tools.h"

#include <imgui.h>

namespace MyApp {

void DrawSettingsPage(ToolContext& ctx) {
    dnd::Settings& s = ctx.settings;

    ImGui::SeparatorText("Appearance");
    const dnd::ThemeId themes[] = {dnd::ThemeId::DarkFantasy, dnd::ThemeId::Parchment, dnd::ThemeId::HighContrast};
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo("Theme", themeName(s.theme))) {
        for (dnd::ThemeId t : themes) {
            if (ImGui::Selectable(themeName(t), s.theme == t)) {
                s.theme = t;
                ApplyTheme(t, ctx.dpiScale);
                saveSettings();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    float percent = s.fontScale * 100.0f;
    if (ImGui::SliderFloat("Text size", &percent, 90.0f, 150.0f, "%.0f%%")) {
        s.fontScale = percent / 100.0f;
        ImGui::GetStyle().FontScaleMain = s.fontScale;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) saveSettings();

    ImGui::SeparatorText("5etools data");
    DrawDataSettings(ctx);
}

} // namespace MyApp
