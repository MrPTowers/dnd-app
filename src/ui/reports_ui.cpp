// Problem reports (#461): the app's "Report a problem" window, players' reports arriving through their pages, and
// the Settings card that lists them (each can become a GitHub issue).

#include "core/log.h"
#include "core/reports.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include "IconsFontAwesome6.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

#include <GLFW/glfw3.h>

#include <filesystem>

#ifndef DND_APP_VERSION
#define DND_APP_VERSION "dev"
#endif

namespace MyApp {

namespace fs = std::filesystem;

namespace {
struct ReportState {
    int captureFrames = -1; // >0: frames left before the window is captured; 0: open the window
    bool open = false;
    std::string view, note;
    bool withPicture = true, withLog = true;
    std::vector<dnd::ProblemReport> list;
    bool listed = false;
};
ReportState& self() {
    static ReportState s;
    return s;
}
std::string reportsDir() { return dnd::userFile("reports"); }
std::string pendingPicture() { return reportsDir() + "/pending.png"; }

std::string logTail(std::size_t lines) {
    std::string text = dnd::readFile(dnd::log::path()).value_or("");
    std::size_t pos = text.size(), found = 0;
    while (pos > 0 && found <= lines) {
        pos = text.rfind('\n', pos - 1);
        if (pos == std::string::npos) return text;
        ++found;
    }
    return text.substr(pos + 1);
}
} // namespace

void SavePlayerReport(const std::string& character, const std::string& actionJson) {
    std::string jpeg;
    auto report = dnd::reportFromAction(actionJson, character, &jpeg);
    if (!report) return;
    report->version = DND_APP_VERSION;
    if (!dnd::saveReport(reportsDir(), *report, jpeg)) return;
    self().listed = false;
    dnd::log::info("Problem report from " + character);
    Toast(ICON_FA_BUG "  Problem report from " + character + ": see Settings > Problem reports");
}

void OpenProblemReport(const std::string& view) {
    ReportState& s = self();
    if (s.open || s.captureFrames >= 0) return;
    s.view = view;
    s.note.clear();
    s.captureFrames = 2; // let the palette that asked close first
}

void CaptureProblemReportPicture(GLFWwindow* window) {
    ReportState& s = self();
    if (s.captureFrames < 0) return;
    if (s.captureFrames > 0) {
        --s.captureFrames;
        if (s.captureFrames > 0) return;
    }
    std::error_code ec;
    fs::create_directories(fs::u8path(reportsDir()), ec);
    SaveFramebufferPng(window, pendingPicture());
    s.captureFrames = -1;
    s.open = true;
}

void DrawProblemReportWindow() {
    ReportState& s = self();
    if (!s.open) return;
    ImGui::OpenPopup("Report a problem");
    ImGui::SetNextWindowSize(ImVec2(Px(520), 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Report a problem", &s.open, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ui::WrapText(palette().textMuted, "What happened, and what did you expect? The report is kept in Settings > "
                                      "Problem reports, where it can become a GitHub issue.");
    ImGui::InputTextMultiline("##report_note", &s.note, ImVec2(Px(500), Px(140)));
    ImGui::Checkbox("Include a picture of the window", &s.withPicture);
    ImGui::Checkbox("Include the app's recent log lines", &s.withLog);
    ui::FitTextColored(palette().textMuted, "Where: " + s.view + "    Version: " DND_APP_VERSION);
    ImGui::BeginDisabled(s.note.empty());
    if (ui::Button(ICON_FA_PAPER_PLANE "  Save report")) {
        dnd::ProblemReport r;
        r.from = "DM";
        r.note = s.note.substr(0, dnd::kMaxReportNote);
        r.view = s.view;
        r.version = DND_APP_VERSION;
        r.device = WindowSystemName();
        if (s.withLog) r.logTail = logTail(200);
        if (dnd::saveReport(reportsDir(), r)) {
            std::error_code ec;
            if (s.withPicture &&
                (fs::rename(fs::u8path(pendingPicture()), fs::u8path(reportsDir()) / (r.id + ".png"), ec), !ec)) {
                r.picture = r.id + ".png";
                dnd::saveReport(reportsDir(), r);
            }
            Toast(ICON_FA_BUG "  Report saved: Settings > Problem reports");
        }
        s.listed = false;
        s.open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel")) {
        s.open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

int ProblemReportCount() {
    ReportState& s = self();
    if (!s.listed) {
        s.list = dnd::listReports(reportsDir());
        s.listed = true;
    }
    return static_cast<int>(s.list.size());
}

void DrawProblemReports() {
    ReportState& s = self();
    const Palette& p = palette();
    ProblemReportCount();
    if (ui::Button(ICON_FA_BUG "  Report a problem")) OpenProblemReport("Settings");
    if (s.list.empty()) {
        ui::WrapText(p.textMuted, "No reports. Players can send one from the foot of their page; you can from here "
                                  "or the command palette.");
        return;
    }
    const dnd::ProblemReport* remove = nullptr;
    for (const auto& r : s.list) {
        ImGui::PushID(r.id.c_str());
        ImGui::Separator();
        ui::FitText(r.from + "  ·  " + r.time + (r.view.empty() ? "" : "  ·  " + r.view) +
                    (r.version.empty() ? "" : "  ·  " + r.version));
        ui::WrapText(p.text, r.note);
        if (!r.device.empty()) ui::WrapText(p.textMuted, r.device);
        if (ui::Button(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  Open a GitHub issue"))
            OpenExternal(dnd::githubIssueUrl(r));
        ui::Tooltip("Opens a new issue with the report's text filled in. Attach the picture by hand.");
        if (!r.picture.empty()) {
            ui::FlowSameLine(Px(130));
            if (ui::Button(ICON_FA_IMAGE "  Picture"))
                OpenExternal((fs::u8path(reportsDir()) / fs::u8path(r.picture)).u8string());
        }
        ui::FlowSameLine(Px(110));
        if (ui::Button(ICON_FA_COPY "  Copy")) ImGui::SetClipboardText(dnd::reportMarkdown(r).c_str());
        ui::FlowSameLine(Px(110));
        if (ui::Button(ICON_FA_TRASH "  Delete")) remove = &r;
        ImGui::PopID();
    }
    if (remove) {
        dnd::deleteReport(reportsDir(), *remove);
        s.listed = false;
    }
}

} // namespace MyApp
