// Whispers (#391): the DM's inbox. A floating window with a thread per player character: read, answer, and see
// whether the player has read the DM's lines. Opened from the envelope in the top bar (unread badge there).
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include "core/whispers.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <ctime>

namespace MyApp {

namespace {
struct WhisperWindowState {
    bool open = false;
    std::string thread; // the character
    std::string draft;
    bool scrollDown = false;
    bool focusInput = false;
};
WhisperWindowState& ws() {
    static WhisperWindowState s;
    return s;
}
long long nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}
std::string clockText(long long ms) {
    const std::time_t t = static_cast<std::time_t>(ms / 1000);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buf[16];
    std::strftime(buf, sizeof(buf), "%H:%M", &local);
    return buf;
}
} // namespace

bool& WhispersOpen() { return ws().open; }

void OpenWhisperThread(const std::string& character) {
    ws().open = true;
    ws().thread = character;
    ws().scrollDown = ws().focusInput = true;
}

void WhisperArrived(const std::string& character, const std::string& text) {
    Toast(character + " whispers: " + text, ToastKind::Info, [character] { OpenWhisperThread(character); }, "Answer");
    if (ws().open && ws().thread == character) ws().scrollDown = true;
}

void DrawWhispersWindow() {
    WhisperWindowState& st = ws();
    if (!st.open) return;
    if (!campaigns().active()) {
        st.open = false;
        return;
    }
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(em * 34, em * 26), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - em * 36, vp->WorkPos.y + em * 4),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(em * 22, em * 14), ImVec2(FLT_MAX, FLT_MAX));
    if (!ImGui::Begin(ICON_FA_ENVELOPE "  Whispers###whispers", &st.open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    dnd::Whispers& w = campaigns().whispers;
    std::vector<std::string> names = CampaignPlayerNames();
    for (const auto& x : w.list) // a thread whose link was removed stays readable
        if (std::find(names.begin(), names.end(), x.character) == names.end()) names.push_back(x.character);
    if (names.empty()) {
        ui::WrapText(p.textMuted, "No one to whisper with yet. Share a character's player link first (Characters "
                                  "page, Sharing); then the DM and that player can whisper here.");
        ImGui::End();
        return;
    }
    if (std::find(names.begin(), names.end(), st.thread) == names.end()) st.thread = names.front();

    // Left: the threads, with unread counts.
    const float listWidth = std::min(em * 9, ImGui::GetContentRegionAvail().x * 0.35f);
    ImGui::BeginChild("threads", ImVec2(listWidth, 0), ImGuiChildFlags_Borders);
    for (const auto& n : names) {
        const int unread = dnd::unreadWhispers(w, n, true);
        const std::string label = unread ? n + " (" + std::to_string(unread) + ")" : n;
        if (ui::FitSelectable(std::string(label).append("##").append(n), st.thread == n)) {
            st.thread = n;
            st.scrollDown = st.focusInput = true;
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // Right: the thread and the box to answer.
    ImGui::BeginGroup();
    const float inputHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("thread", ImVec2(0, -inputHeight), ImGuiChildFlags_Borders);
    bool any = false;
    for (const auto& x : w.list) {
        if (x.character != st.thread) continue;
        any = true;
        const std::string who = x.fromDm ? "You" : x.character;
        ImGui::TextColored(x.fromDm ? p.accent : p.info, "%s", who.c_str());
        ImGui::SameLine();
        const std::string meta = clockText(x.timeMs) + (x.fromDm ? (x.read ? "  · seen" : "") : "");
        ImGui::TextColored(p.textMuted, "%s", meta.c_str());
        ui::WrapText(p.text, x.text);
        ImGui::Spacing();
    }
    if (!any) ui::WrapText(p.textMuted, "No whispers with " + st.thread + " yet. Only you and their player see these.");
    if (st.scrollDown) {
        ImGui::SetScrollHereY(1.0f);
        st.scrollDown = false;
    }
    ImGui::EndChild();
    // Reading the thread marks the player's lines as read (their page shows "seen").
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && dnd::markWhispersRead(w, st.thread, true)) {
        SaveWhispers();
        RepublishPlayerPages();
    }
    const std::string sendLabel = ICON_FA_PAPER_PLANE "  Send";
    const float sendWidth = ImGui::CalcTextSize(sendLabel.c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetNextItemWidth(
        std::max(em * 4, ImGui::GetContentRegionAvail().x - sendWidth - ImGui::GetStyle().ItemSpacing.x));
    if (st.focusInput) {
        ImGui::SetKeyboardFocusHere();
        st.focusInput = false;
    }
    bool send = ImGui::InputTextWithHint("##whisper", ("Whisper to " + st.thread).c_str(), &st.draft,
                                         ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::BeginDisabled(st.draft.find_first_not_of(" \t") == std::string::npos);
    send |= ui::PrimaryButton(sendLabel.c_str());
    ImGui::EndDisabled();
    if (send && dnd::addWhisper(w, st.thread, true, st.draft, nowMs())) {
        st.draft.clear();
        st.scrollDown = st.focusInput = true;
        SaveWhispers();
        RepublishPlayerPages();
    } else if (send) {
        st.focusInput = true;
    }
    ImGui::EndGroup();
    ImGui::End();
}

} // namespace MyApp
