#pragma once

// Problem reports (#461): "Report a problem" from the app and from players' pages. Each report is kept in the
// user's settings folder (reports/<id>.json, with <id>.jpg when it has a picture) until the DM deletes it, and can
// become a GitHub issue with its text filled in. Players need no GitHub account.

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct ProblemReport {
    std::string id;      // "r<milliseconds>", also the file name
    std::string from;    // "DM" or the character's name
    std::string note;    // what happened, in the reporter's words
    std::string view;    // the page or tab
    std::string version; // the app's version
    std::string device;  // players: browser and screen; the app: the system
    std::string time;    // "2026-12-12 21:40"
    std::string picture; // the picture's file name next to the report ("" = none)
    std::string logTail; // the app's last log lines (app reports)
    // Kept by the Reports page (#491):
    std::string status; // "" = open, "filed" (a GitHub issue was made for it), "fixed"
    int issue = 0;      // the GitHub issue's number (0 = none yet)
    bool seen = false;  // false until the Reports page has been opened with it there: "New"
};

inline constexpr std::size_t kMaxReportNote = 2000, kMaxReportView = 100, kMaxReportDevice = 300;

// True when a player action is a report ({"op":"report", ...}).
bool isReportAction(const std::string& actionJson);
// The report in a player action (cut to the limits), and its picture's JPEG bytes when it has a readable one.
std::optional<ProblemReport> reportFromAction(const std::string& actionJson, const std::string& from,
                                              std::string* jpeg = nullptr);

// Saves the report (and its picture) in `dir`; fills in its id and picture name. False when it couldn't.
bool saveReport(const std::string& dir, ProblemReport& report, const std::string& jpeg = "");
// Saves a listed report's status, issue and seen flag (its other fields stay as they were).
bool updateReport(const std::string& dir, const ProblemReport& report);
// The reports in `dir`, newest first.
std::vector<ProblemReport> listReports(const std::string& dir);
void deleteReport(const std::string& dir, const ProblemReport& report);

// The report as markdown for an issue (note, details, the log in a fenced block).
std::string reportMarkdown(const ProblemReport& report);
// A "new issue" address on GitHub with the title and text filled in (the text cut to keep the address short).
std::string githubIssueUrl(const ProblemReport& report);
// The address of the app's GitHub issue `number`.
std::string githubIssueLink(int number);
// An issue number from what the DM types or pastes: "489", "#489" or the issue's address; 0 when there's none.
int issueNumberFrom(const std::string& text);

} // namespace dnd
