#include "test_framework.h"

#include "core/changelog.h"

TEST(changelog_parse_and_compare) {
    const auto entries = dnd::parseChangelog("# Changelog\n\nIntro.\n\n## 0.11.1 - 2026-12-02\n\n- Downloads\n\n"
                                             "## 0.11.0 - 2026-12-01\n\n- First\n### Sub\n- more\n");
    CHECK(entries.size() == 2);
    CHECK(entries[0].version == "0.11.1" && entries[0].date == "2026-12-02" && entries[0].body == "- Downloads");
    CHECK(entries[1].body.find("### Sub") != std::string::npos);
    CHECK(dnd::compareVersions("0.10.0", "0.9.3") == 1);
    CHECK(dnd::compareVersions("0.11", "0.11.0") == 0);
    CHECK(dnd::compareVersions("1.0.0", "1.0.1") == -1);
    CHECK(dnd::changesSince(entries, "0.11.0", "0.11.1").size() == 1);
    CHECK(dnd::changesSince(entries, "", "0.11.0").size() == 1);
    CHECK(dnd::changesSince(entries, "0.11.1", "0.11.1").empty());
}

TEST(changelog_compare_release_candidates) {
    CHECK(dnd::compareVersions("1.0.0-rc.1", "1.0.0-rc.2") == -1);
    CHECK(dnd::compareVersions("1.0.0-rc.2", "1.0.0") == -1);
    CHECK(dnd::compareVersions("1.0.0-rc.10", "1.0.0-rc.9") == 1);
    CHECK(dnd::compareVersions("1.0.0-rc.1", "0.55.20") == 1);
    CHECK(dnd::compareVersions("1.0.0-rc.1", "1.0.0-rc.1") == 0);
    CHECK(dnd::compareVersions("1.0.1", "1.0.0-rc.3") == 1);
    // A development build comes before its release and the candidates, after the release before it (#561).
    CHECK(dnd::compareVersions("2.0.0-rc.1", "2.0.0-dev") == 1 && dnd::compareVersions("2.0.0", "2.0.0-dev") == 1);
    CHECK(dnd::compareVersions("1.1.0", "2.0.0-dev") == -1);
}
