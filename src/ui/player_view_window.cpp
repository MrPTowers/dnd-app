// The Player View: a second window for a TV or monitor showing the initiative order with
// health descriptors, or a handout image. Controlled from the top bar.

#include "core/player_view.h"
#include "ui/application.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <portable-file-dialogs.h>

#include <algorithm>
#include <filesystem>
#include <memory>

namespace MyApp {

namespace {

struct PlayerViewState {
    bool open = false;
    int monitor = -1; // -1 = window, else fullscreen on that monitor
    std::string handoutPath;
    std::unique_ptr<pfd::open_file> picker;
};

PlayerViewState& pv() {
    static PlayerViewState s;
    return s;
}

bool ownWindows() { return (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) != 0; }

ImVec4 healthColor(int level) {
    const Palette& p = palette();
    switch (level) {
    case 0: return p.success;
    case 1: return ui::Mix(p.success, p.warning, 0.5f);
    case 2: return p.warning;
    case 3: return p.danger;
    default: return p.textMuted;
    }
}

void centeredText(const std::string& text, const ImVec4& color) {
    const float width = ImGui::CalcTextSize(text.c_str()).x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), (ImGui::GetWindowWidth() - width) * 0.5f));
    ImGui::TextColored(color, "%s", text.c_str());
}

void drawHandout(const dnd::PlayerView& view, float scale) {
    const Texture tex = LoadTexture(pv().handoutPath);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float captionHeight = ImGui::GetFontSize() * 1.6f * scale + ImGui::GetStyle().ItemSpacing.y;
    if (!tex.valid()) {
        centeredText("The image couldn't be shown", palette().textMuted);
        return;
    }
    const float maxW = avail.x, maxH = std::max(10.0f, avail.y - captionHeight);
    const float k = std::min(maxW / static_cast<float>(tex.width), maxH / static_cast<float>(tex.height));
    const ImVec2 size(static_cast<float>(tex.width) * k, static_cast<float>(tex.height) * k);
    ImGui::SetCursorPos(
        ImVec2(ImGui::GetCursorPosX() + (maxW - size.x) * 0.5f, ImGui::GetCursorPosY() + (maxH - size.y) * 0.5f));
    ImGui::Image(ImTextureRef(tex.id), size);
    ScopedFont font(fonts().heading, 1.4f * scale);
    centeredText(view.handoutTitle, palette().text);
}

void drawIdle(float scale) {
    const Palette& p = palette();
    const float h = ImGui::GetContentRegionAvail().y;
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + h * 0.32f);
    {
        ScopedFont font(fonts().heading, 4.0f * scale);
        centeredText(ICON_FA_DICE_D20, p.accent);
    }
    {
        ScopedFont font(fonts().heading, 2.0f * scale);
        centeredText(campaigns().active() ? campaigns().campaign->name() : std::string("DnD Toolbox"), p.text);
    }
    ScopedFont font(fonts().ui, 1.2f * scale);
    centeredText("Waiting for the DM...", p.textMuted);
}

void drawCombat(const dnd::PlayerView& view, float scale) {
    const Palette& p = palette();
    {
        ScopedFont font(fonts().ui, 1.2f * scale);
        ImGui::TextColored(p.textMuted, "Round %d", view.round);
    }
    {
        ScopedFont font(fonts().heading, 2.6f * scale);
        centeredText(view.current + "'s turn", p.accent);
    }
    if (!view.upNext.empty()) {
        ScopedFont font(fonts().ui, 1.3f * scale);
        centeredText("Up next: " + view.upNext, p.textMuted);
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("order", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::PushFont(fonts().ui, ImGui::GetStyle().FontSizeBase * 1.5f * scale);
    const float rowHeight = ImGui::GetFontSize() * 2.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (const auto& e : view.entries) {
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        if (e.current) {
            dl->AddRectFilled(start, ImVec2(start.x + width, start.y + rowHeight),
                              ImGui::GetColorU32(ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.18f)), 8.0f * scale);
            dl->AddRectFilled(start, ImVec2(start.x + 6.0f * scale, start.y + rowHeight), ImGui::GetColorU32(p.accent),
                              3.0f * scale);
        }
        ImGui::SetCursorScreenPos(
            ImVec2(start.x + ImGui::GetFontSize() * 0.6f, start.y + (rowHeight - ImGui::GetFontSize()) * 0.5f));
        const char* icon = e.lair ? ICON_FA_DUNGEON : e.down ? ICON_FA_SKULL : e.player ? ICON_FA_USER : ICON_FA_DRAGON;
        ImGui::TextColored(e.down ? p.textMuted : e.player ? p.info : p.textMuted, "%s", icon);
        ImGui::SameLine(ImGui::GetFontSize() * 2.2f);
        {
            ScopedFont name(fonts().heading, 1.5f * scale * 1.1f);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - (ImGui::GetFontSize() - ImGui::GetFontSize() / 1.1f) * 0.4f);
            ImGui::TextColored(e.down ? p.textMuted : e.current ? p.accent : p.text, "%s", e.name.c_str());
        }
        if (!e.health.empty()) {
            ImGui::SameLine(0, ImGui::GetFontSize() * 1.2f);
            ImGui::TextColored(healthColor(e.healthLevel), ICON_FA_HEART "  %s", e.health.c_str());
        }
        for (const auto& c : e.conditions) {
            ImGui::SameLine(0, ImGui::GetFontSize() * 0.6f);
            ui::Chip(c.c_str(), p.warning);
        }
        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + rowHeight + ImGui::GetStyle().ItemSpacing.y));
        ImGui::Dummy(ImVec2(0, 0));
    }
    ImGui::PopFont();
    ImGui::EndChild();
}

} // namespace

dnd::PlayerView CurrentPlayerView() {
    dnd::PlayerView view = dnd::buildPlayerView(CurrentEncounter());
    if (!pv().handoutPath.empty()) {
        view.handoutPath = pv().handoutPath;
        view.handoutTitle = std::filesystem::u8path(pv().handoutPath).stem().u8string();
    }
    return view;
}

bool& PlayerViewOpen() { return pv().open; }

void ShowHandout(const std::string& absolutePath) {
    pv().handoutPath = absolutePath;
    if (!pv().open) pv().open = true;
    Toast("Showing " + std::filesystem::u8path(absolutePath).filename().u8string() + " to the players",
          ToastKind::Info);
}

void ClearHandout() { pv().handoutPath.clear(); }

void DrawPlayerViewWindow() {
    PlayerViewState& s = pv();
    if (s.picker && s.picker->ready(0)) {
        const auto files = s.picker->result();
        s.picker.reset();
        if (!files.empty()) ShowHandout(files.front());
    }
    if (!s.open) return;

    const auto& monitors = ImGui::GetPlatformIO().Monitors;
    if (s.monitor >= monitors.Size || !ownWindows()) s.monitor = -1;
    const bool fullscreen = s.monitor >= 0;
    ImGuiWindowClass wc;
    if (ownWindows()) {
        // Always its own OS window, with the system title bar unless fullscreen.
        wc.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
        if (fullscreen)
            wc.ViewportFlagsOverrideSet |= ImGuiViewportFlags_NoDecoration;
        else
            wc.ViewportFlagsOverrideClear = ImGuiViewportFlags_NoDecoration;
    }
    ImGui::SetNextWindowClass(&wc);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking;
    if (fullscreen) {
        const ImGuiPlatformMonitor& m = monitors[s.monitor];
        ImGui::SetNextWindowPos(m.MainPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(m.MainSize, ImGuiCond_Always);
        flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings;
    } else {
        const ImGuiViewport* main = ImGui::GetMainViewport();
        // Open beside the main window so it becomes its own window right away.
        const ImVec2 pos = ownWindows() ? ImVec2(main->Pos.x + main->Size.x * 0.55f, main->Pos.y + 60)
                                        : ImVec2(main->Pos.x + main->Size.x * 0.3f, main->Pos.y + 80);
        ImGui::SetNextWindowPos(pos, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(960, 600), ImGuiCond_FirstUseEver);
        if (ownWindows()) flags |= ImGuiWindowFlags_NoTitleBar; // the system title bar is enough
    }
    ImGui::PushStyleColor(ImGuiCol_WindowBg, palette().background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28, 22));
    const bool visible = ImGui::Begin(ICON_FA_TV "  Player View###player_view", &s.open, flags);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (visible) {
        const float scale = std::clamp(ImGui::GetWindowHeight() / 760.0f, 0.75f, 3.0f);
        const dnd::PlayerView view = CurrentPlayerView();
        if (!view.handoutTitle.empty())
            drawHandout(view, scale);
        else if (view.combat)
            drawCombat(view, scale);
        else
            drawIdle(scale);
    }
    ImGui::End();
}

void DrawPlayerViewControls() {
    PlayerViewState& s = pv();
    const Palette& p = palette();
    ImGui::SeparatorText(ICON_FA_TV "  Player View");
    ImGui::Checkbox("Show the Player View", &s.open);
    ui::Tooltip("A window for a TV or second monitor: the initiative order with health descriptors instead of "
                "numbers, or a handout");

    const auto& monitors = ImGui::GetPlatformIO().Monitors;
    std::string current = s.monitor < 0 ? "Window (drag it to the other screen)" : "";
    std::vector<std::string> labels;
    labels.reserve(static_cast<std::size_t>(monitors.Size));
    for (int i = 0; i < monitors.Size; ++i) {
        labels.push_back("Fullscreen on monitor " + std::to_string(i + 1) + " (" +
                         std::to_string(static_cast<int>(monitors[i].MainSize.x)) + "x" +
                         std::to_string(static_cast<int>(monitors[i].MainSize.y)) + ")");
        if (s.monitor == i) current = labels.back();
    }
    ImGui::BeginDisabled(!ownWindows());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
    if (ImGui::BeginCombo("##screen", current.c_str())) {
        if (ImGui::Selectable("Window (drag it to the other screen)", s.monitor < 0)) s.monitor = -1;
        for (int i = 0; i < monitors.Size; ++i)
            if (ImGui::Selectable(labels[static_cast<std::size_t>(i)].c_str(), s.monitor == i)) {
                s.monitor = i;
                s.open = true;
            }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (!ownWindows())
        ui::Tooltip("Turn on \"Let tool windows be dragged outside the main window\" in Settings to give the "
                    "Player View its own window");

    ImGui::Spacing();
    ImGui::TextColored(p.textMuted, "Handout");
    if (!s.handoutPath.empty()) {
        ImGui::TextColored(p.accent, ICON_FA_IMAGE "  %s",
                           std::filesystem::u8path(s.handoutPath).filename().u8string().c_str());
        if (ui::PrimaryButton(ICON_FA_LIST_OL "  Back to initiative")) ClearHandout();
        ImGui::SameLine();
    }
    ImGui::BeginDisabled(s.picker != nullptr || !pfd::settings::available());
    if (ImGui::Button(ICON_FA_IMAGE "  Show an image...")) {
        const std::string start = vaultStore().ready() ? vaultStore().index().root() : std::string();
        s.picker =
            std::make_unique<pfd::open_file>("Show an image to the players", start,
                                             std::vector<std::string>{"Images", "*.png *.jpg *.jpeg *.gif *.bmp"});
    }
    ImGui::EndDisabled();
    ImGui::TextColored(p.textMuted, "Or right-click an image in a note: Show to players");
}

} // namespace MyApp
