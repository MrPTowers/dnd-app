// Problem reports (#461): the app's "Report a problem" window, players' reports arriving through their pages, and
// the Reports page that lists them (#491; each can become a GitHub issue), and a short Settings card pointing there.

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

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>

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
    // The Reports page (#491): its filters, the issue numbers being typed, and the reports first seen this visit.
    int statusFilter = 0;
    std::string player;
    std::map<std::string, std::string> typedIssue;
    std::set<std::string> fresh;
    int lastFrame = -10;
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
    Toast(ICON_FA_BUG "  Problem report from " + character + ": see Reports");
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
    if (!ImGui::BeginPopupModal("Report a problem", &s.open, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!s.open) dnd::removeFile(pendingPicture()); // closed with its x
        return;
    }
    ui::WrapText(palette().textMuted, "What happened, and what did you expect? The report is kept on the Reports "
                                      "page, where it can become a GitHub issue.");
    ImGui::InputTextMultiline("##report_note", &s.note, ImVec2(Px(500), Px(140)));
    ImGui::Checkbox("Include a picture of the window", &s.withPicture);
    ImGui::Checkbox("Include the app's recent log lines", &s.withLog);
    ui::FitTextColored(palette().textMuted, "Where: " + s.view + "    Version: " DND_APP_VERSION);
    ImGui::BeginDisabled(s.note.empty());
    if (ui::Button(ICON_FA_PAPER_PLANE "  Save report")) {
        dnd::ProblemReport r;
        r.from = "DM";
        r.seen = true; // the DM's own: not New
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
            Toast(ICON_FA_BUG "  Report saved: see Reports");
        }
        dnd::removeFile(pendingPicture()); // left when the picture wasn't wanted
        s.listed = false;
        s.open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel")) {
        dnd::removeFile(pendingPicture());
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

int NewProblemReportCount() {
    ProblemReportCount();
    const ReportState& s = self();
    return static_cast<int>(
        std::count_if(s.list.begin(), s.list.end(), [](const dnd::ProblemReport& r) { return !r.seen; }));
}

namespace {
enum StatusFilter { kAllStatus, kNew, kOpen, kFiled, kFixed };

bool isNew(const ReportState& s, const dnd::ProblemReport& r) { return !r.seen || s.fresh.count(r.id) > 0; }

bool matches(const ReportState& s, const dnd::ProblemReport& r) {
    if (!s.player.empty() && r.from != s.player) return false;
    switch (s.statusFilter) {
    case kNew: return isNew(s, r);
    case kOpen: return r.status.empty();
    case kFiled: return r.status == "filed";
    case kFixed: return r.status == "fixed";
    default: return true;
    }
}

void save(ReportState& s, const dnd::ProblemReport& r) {
    if (!dnd::updateReport(reportsDir(), r)) Toast(ICON_FA_TRIANGLE_EXCLAMATION "  Couldn't save the report");
    s.listed = false;
}

// A row of chips that wrap (#313).
bool filterChip(const std::string& label, bool on) {
    const Palette& p = palette();
    ui::FlowSameLine(ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 4);
    return ui::Chip(label.c_str(), on ? p.accent : p.textMuted);
}

void drawReport(ReportState& s, dnd::ProblemReport& r, const dnd::ProblemReport*& remove) {
    const Palette& p = palette();
    ImGui::PushID(r.id.c_str());
    ImGui::Separator();
    ImGui::Spacing();
    // Its status first: New (not seen before this visit), then Open, Filed (with the issue) or Fixed.
    const bool fresh = isNew(s, r);
    const std::string status = r.status == "fixed" ? "Fixed" : r.status == "filed" ? "Filed" : "Open";
    const ImVec4 statusColor = r.status == "fixed" ? p.success : r.status == "filed" ? p.info : p.textMuted;
    if (fresh) {
        ui::Chip("New", p.accent);
        ImGui::SameLine();
    }
    ui::Chip(status.c_str(), statusColor);
    ImGui::SameLine();
    ui::FitText(r.from + "  \xc2\xb7  " + r.time + (r.view.empty() ? "" : "  \xc2\xb7  " + r.view) +
                (r.version.empty() ? "" : "  \xc2\xb7  " + r.version));
    ui::WrapText(p.text, r.note);
    if (!r.device.empty()) ui::WrapText(p.textMuted, r.device);
    ImGui::Spacing();

    if (r.issue > 0) {
        const std::string issue = ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  Issue #" + std::to_string(r.issue);
        if (ui::Button(issue.c_str())) OpenExternal(dnd::githubIssueLink(r.issue));
        ui::Tooltip("Opens the GitHub issue made for this report.");
    } else {
        if (ui::Button(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  Open a GitHub issue"))
            OpenExternal(dnd::githubIssueUrl(r));
        ui::Tooltip("Opens a new issue with the report's text filled in. Attach the picture by hand, then type the "
                    "issue's number here so the report links to it.");
        std::string& typed = s.typedIssue[r.id];
        ui::FlowSameLine(Px(150));
        ImGui::SetNextItemWidth(Px(150));
        ImGui::InputTextWithHint("##issue", "Issue # or address", &typed);
        const int number = dnd::issueNumberFrom(typed);
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_LINK "  Link"));
        ImGui::BeginDisabled(number <= 0);
        if (ui::Button(ICON_FA_LINK "  Link")) {
            r.issue = number;
            if (r.status.empty()) r.status = "filed";
            typed.clear();
            save(s, r);
        }
        ImGui::EndDisabled();
        ui::Tooltip("Remembers the GitHub issue made for this report and marks it Filed.");
    }
    const char* statusButton = r.status == "fixed" ? ICON_FA_ROTATE_LEFT "  Reopen" : ICON_FA_CHECK "  Mark fixed";
    ui::FlowSameLine(ui::ButtonWidth(statusButton));
    if (ui::Button(statusButton)) {
        r.status = r.status == "fixed" ? (r.issue > 0 ? "filed" : "") : "fixed";
        save(s, r);
    }
    if (r.issue > 0 && r.status != "fixed") {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_LINK_SLASH "  Unlink"));
        if (ui::Button(ICON_FA_LINK_SLASH "  Unlink")) {
            r.issue = 0;
            r.status.clear();
            save(s, r);
        }
        ui::Tooltip("Forgets the issue number; the report is Open again.");
    }
    if (!r.picture.empty()) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_IMAGE "  Picture"));
        if (ui::Button(ICON_FA_IMAGE "  Picture"))
            OpenExternal((fs::u8path(reportsDir()) / fs::u8path(r.picture)).u8string());
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_COPY "  Copy"));
    if (ui::Button(ICON_FA_COPY "  Copy")) ImGui::SetClipboardText(dnd::reportMarkdown(r).c_str());
    ui::Tooltip("Copies the report as markdown, for an issue or a message.");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_TRASH "  Delete"));
    if (ui::Button(ICON_FA_TRASH "  Delete")) remove = &r;
    ImGui::Spacing();
    ImGui::PopID();
}
} // namespace

void DrawReportsPage(ToolContext&) {
    ReportState& s = self();
    const Palette& p = palette();
    ProblemReportCount();
    // Opening the page marks what's there as seen; they stay "New" until the next visit (#491).
    const int frame = ImGui::GetFrameCount();
    if (frame - s.lastFrame > 1) s.fresh.clear();
    s.lastFrame = frame;
    for (auto& r : s.list)
        if (!r.seen) {
            s.fresh.insert(r.id);
            r.seen = true;
            dnd::updateReport(reportsDir(), r);
        }

    if (ui::Button(ICON_FA_BUG "  Report a problem")) OpenProblemReport("Reports");
    ImGui::SameLine();
    ui::WrapText(p.textMuted, "Reports from you and from the players' pages (the link at the foot of each page).");
    ImGui::Spacing();
    if (s.list.empty()) {
        ui::EmptyState(ICON_FA_BUG, "No reports. Players send them from the foot of their page; you can from here or "
                                    "the command palette.");
        return;
    }

    // Filters: status, then who sent it.
    const auto count = [&s](int filter) {
        const int keep = s.statusFilter;
        const std::string keepPlayer = s.player;
        s.statusFilter = filter;
        s.player.clear();
        const auto n =
            std::count_if(s.list.begin(), s.list.end(), [&s](const dnd::ProblemReport& r) { return matches(s, r); });
        s.statusFilter = keep;
        s.player = keepPlayer;
        return std::to_string(n);
    };
    static const char* const names[] = {"All", "New", "Open", "Filed", "Fixed"};
    ImGui::BeginGroup();
    for (int i = 0; i < 5; ++i) {
        ImGui::PushID(i);
        if (filterChip(std::string(names[i]) + " " + count(i), s.statusFilter == i)) s.statusFilter = i;
        ImGui::PopID();
    }
    std::vector<std::string> players;
    for (const auto& r : s.list)
        if (std::find(players.begin(), players.end(), r.from) == players.end()) players.push_back(r.from);
    std::sort(players.begin(), players.end());
    if (players.size() > 1) {
        ImGui::PushID("players");
        if (filterChip("Everyone", s.player.empty())) s.player.clear();
        for (const auto& name : players) {
            ImGui::PushID(name.c_str());
            if (filterChip(name, s.player == name)) s.player = s.player == name ? "" : name;
            ImGui::PopID();
        }
        ImGui::PopID();
    } else {
        s.player.clear();
    }
    ImGui::EndGroup();
    ImGui::Spacing();

    const dnd::ProblemReport* remove = nullptr;
    bool any = false;
    for (auto& r : s.list) {
        if (!matches(s, r)) continue;
        any = true;
        drawReport(s, r, remove);
    }
    if (!any) ui::WrapText(p.textMuted, "No reports match these filters.");
    if (remove) {
        dnd::deleteReport(reportsDir(), *remove);
        s.listed = false;
    }
}

void DrawProblemReports() {
    const int fresh = NewProblemReportCount(), all = ProblemReportCount();
    ui::WrapText(palette().textMuted,
                 all ? std::to_string(all) + (all == 1 ? " report" : " reports") +
                           (fresh ? ", " + std::to_string(fresh) + " new." : ".") +
                           " They're on the Reports page, where each can become a GitHub issue."
                     : "No reports. They're listed on the Reports page, where each can become a GitHub issue.");
    if (ui::Button(ICON_FA_BUG "  Open Reports")) RequestPage("reports");
}

} // namespace MyApp
