#include "test_framework.h"

#include "core/reports.h"

#include <filesystem>

namespace fs = std::filesystem;

TEST(reports_from_action_and_storage) {
    CHECK(dnd::isReportAction(R"({"op":"report","note":"x"})") && !dnd::isReportAction(R"({"op":"roll"})"));
    std::string jpeg;
    const auto r = dnd::reportFromAction(
        R"({"op":"report","note":"The HP bar went blank","view":"Actions","device":"Safari, 390x844",
            "picture":"data:image/jpeg;base64,/9j/AAEC"})",
        "Leif", &jpeg);
    CHECK(r && r->from == "Leif" && r->note == "The HP bar went blank" && r->view == "Actions");
    CHECK(jpeg.size() == 6 && static_cast<unsigned char>(jpeg[0]) == 0xff);
    CHECK(!dnd::reportFromAction(R"({"op":"report","note":""})", "Leif")); // nothing said
    const auto longNote = dnd::reportFromAction(R"({"op":"report","note":")" + std::string(5000, 'a') + "\"}", "X");
    CHECK(longNote && longNote->note.size() == dnd::kMaxReportNote);

    const std::string dir = "test_reports_dir";
    fs::remove_all(dir);
    dnd::ProblemReport saved = *r;
    saved.version = "1.0.0-rc.1";
    CHECK(dnd::saveReport(dir, saved, jpeg));
    CHECK(!saved.id.empty() && saved.picture == saved.id + ".jpg" && fs::exists(dir + "/" + saved.picture));
    dnd::ProblemReport second{"",
                              "DM",
                              "Crash on the World page",
                              "World",
                              "1.0.0-rc.1",
                              "Windows",
                              "2099-01-01 10:00",
                              "",
                              "line 1\nline 2",
                              "",
                              0,
                              false};
    CHECK(dnd::saveReport(dir, second));
    const auto list = dnd::listReports(dir);
    CHECK(list.size() == 2 && list[0].from == "DM" && list[1].from == "Leif" && list[0].logTail == "line 1\nline 2");
    dnd::deleteReport(dir, list[1]);
    CHECK(dnd::listReports(dir).size() == 1 && !fs::exists(dir + "/" + saved.picture));
    fs::remove_all(dir);
}

TEST(reports_markdown_and_issue_url) {
    dnd::ProblemReport r{"r1",
                         "Leif",
                         "Spell slots reset\nafter a short rest",
                         "Spells",
                         "1.0.0-rc.1",
                         "Chrome, 1280x800",
                         "2026-12-12 21:40",
                         "r1.jpg",
                         std::string(20000, 'L'),
                         "",
                         0,
                         false};
    const std::string md = dnd::reportMarkdown(r);
    CHECK(md.find("- **From:** Leif") != std::string::npos && md.find("r1.jpg") != std::string::npos);
    const std::string url = dnd::githubIssueUrl(r);
    CHECK(url.rfind("https://github.com/MrPTowers/dnd-app/issues/new?title=Spell%20slots%20reset&body=", 0) == 0);
    CHECK(url.size() < 7000); // the long log was cut
    r.logTail = "short";
    CHECK(dnd::githubIssueUrl(r).find("short") != std::string::npos);
}

TEST(reports_status_issue_and_seen) {
    // The Reports page (#491): a report is New until seen, then open, filed with its issue, or fixed.
    const std::string dir = "test_reports_status_dir";
    fs::remove_all(dir);
    dnd::ProblemReport r{"", "Tenzin", "Missing un-armed strike", "Tenzin", "1.0.0", "Chrome", "", "", "", "",
                         0,  false};
    CHECK(dnd::saveReport(dir, r));
    auto list = dnd::listReports(dir);
    CHECK(list.size() == 1 && !list[0].seen && list[0].status.empty() && list[0].issue == 0);
    list[0].seen = true;
    list[0].status = "filed";
    list[0].issue = 490;
    list[0].note = "changed by mistake"; // only the status, issue and seen flag are saved
    CHECK(dnd::updateReport(dir, list[0]));
    list = dnd::listReports(dir);
    CHECK(list[0].seen && list[0].status == "filed" && list[0].issue == 490 &&
          list[0].note == "Missing un-armed strike");
    list[0].status = "";
    list[0].issue = 0;
    CHECK(dnd::updateReport(dir, list[0]));
    list = dnd::listReports(dir);
    CHECK(list[0].status.empty() && list[0].issue == 0 && list[0].seen);
    dnd::ProblemReport bad = list[0];
    bad.id = "../x";
    CHECK(!dnd::updateReport(dir, bad));
    fs::remove_all(dir);

    CHECK(dnd::githubIssueLink(489) == "https://github.com/MrPTowers/dnd-app/issues/489");
    CHECK(dnd::issueNumberFrom("489") == 489 && dnd::issueNumberFrom("#490") == 490);
    CHECK(dnd::issueNumberFrom("https://github.com/MrPTowers/dnd-app/issues/491") == 491);
    CHECK(dnd::issueNumberFrom("https://github.com/MrPTowers/dnd-app/issues/491#issuecomment-7675200484") == 491);
    CHECK(dnd::issueNumberFrom("") == 0 && dnd::issueNumberFrom("none") == 0 && dnd::issueNumberFrom("12345678") == 0);
}
