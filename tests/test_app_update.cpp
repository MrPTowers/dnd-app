#include "test_framework.h"

#include "core/app_update.h"
#include "core/storage.h"

#include <filesystem>

TEST(app_update_parse_release) {
    const std::string json =
        R"({"tag_name":"v0.25.0","html_url":"https://github.com/MrPTowers/dnd-app/releases/tag/v0.25.0",
        "draft":false,"prerelease":false,"assets":[
        {"name":"DnD-Toolbox-0.25.0-x86_64.AppImage","size":1000,"browser_download_url":"https://example.com/a"},
        {"name":"DnD-Toolbox-0.25.0-windows-portable.zip","size":2000,"browser_download_url":"https://example.com/w"}]})";
    const auto win = dnd::parseLatestRelease(json, "-windows-portable.zip");
    CHECK(win && win->version == "0.25.0" && win->assetUrl == "https://example.com/w" && win->assetSize == 2000);
    CHECK(win->pageUrl.find("v0.25.0") != std::string::npos);
    const auto lin = dnd::parseLatestRelease(json, "-x86_64.AppImage");
    CHECK(lin && lin->assetName == "DnD-Toolbox-0.25.0-x86_64.AppImage");
    const auto none = dnd::parseLatestRelease(json, "-macos.dmg");
    CHECK(none && none->assetUrl.empty());
    CHECK(!dnd::parseLatestRelease(R"({"message":"Not Found"})", ".zip"));
    CHECK(!dnd::parseLatestRelease("not json", ".zip"));
    CHECK(!dnd::parseLatestRelease(R"({"tag_name":"v1.0.0","prerelease":true})", ".zip"));
    CHECK(dnd::releaseChangelogUrl("0.25.0").find("/v0.25.0/CHANGELOG.md") != std::string::npos);
}

TEST(app_update_due) {
    CHECK(dnd::updateCheckDue(0, 1000));
    CHECK(!dnd::updateCheckDue(1000, 1000 + 3600));
    CHECK(dnd::updateCheckDue(1000, 1000 + 24 * 3600));
}

TEST(app_update_install_files) {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "dnd_app_update_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path install = root / "install", fresh = root / "new";
    dnd::writeFileAtomic((install / "app.exe").string(), "old exe");
    dnd::writeFileAtomic((install / "assets" / "a.txt").string(), "old a");
    dnd::writeFileAtomic((install / "assets" / "mine.txt").string(), "user file");
    dnd::writeFileAtomic((fresh / "app.exe").string(), "new exe");
    dnd::writeFileAtomic((fresh / "assets" / "a.txt").string(), "new a");
    dnd::writeFileAtomic((fresh / "assets" / "b.txt").string(), "new b");
    const std::string list = (root / "old.txt").string();

    CHECK(dnd::installUpdateFiles(fresh.string(), install.string(), list).empty());
    CHECK(dnd::readFile((install / "app.exe").string()).value_or("") == "new exe");
    CHECK(dnd::readFile((install / "assets" / "b.txt").string()).value_or("") == "new b");
    CHECK(dnd::readFile((install / "assets" / "mine.txt").string()).value_or("") == "user file");
    CHECK(fs::exists(install / "app.exe.old-update"));

    dnd::removeOldUpdateFiles(list);
    CHECK(!fs::exists(install / "app.exe.old-update") && !fs::exists(install / "assets" / "a.txt.old-update"));
    CHECK(!fs::exists(list) && fs::exists(install / "assets" / "mine.txt"));
    CHECK(!dnd::installUpdateFiles((root / "missing").string(), install.string(), list).empty());
    fs::remove_all(root, ec);
}

TEST(app_update_installed_copy) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "dnd_installed_copy_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    CHECK(!dnd::isInstalledCopy(dir.u8string())); // a portable folder
    dnd::writeFileAtomic((dir / "unins000.exe").u8string(), "x");
    CHECK(dnd::isInstalledCopy(dir.u8string())); // the setup's uninstaller beside the program
    CHECK(!dnd::isInstalledCopy(""));
    CHECK(std::string(dnd::kUninstallKey).find("{6C1B9E52-3F0A-4C7E-9B7D-2A4F5E8D1C33}_is1") != std::string::npos);
    fs::remove_all(dir);
}

TEST(app_update_newest_release_with_test_builds) {
    const std::string json = R"([
      {"tag_name": "v1.0.0-rc.2", "prerelease": true, "html_url": "rc2",
       "assets": [{"name": "DnD-Toolbox-1.0.0-rc.2-windows-portable.zip", "browser_download_url": "u2", "size": 5}]},
      {"tag_name": "v0.56.0", "html_url": "stable",
       "assets": [{"name": "DnD-Toolbox-0.56.0-windows-portable.zip", "browser_download_url": "u1", "size": 4}]},
      {"tag_name": "v1.0.0-rc.1", "prerelease": true, "html_url": "rc1"},
      {"tag_name": "v2.0.0", "draft": true},
      {"tag_name": "v0.55.20", "html_url": "older"}
    ])";
    const auto stable = dnd::parseNewestRelease(json, "-windows-portable.zip", false);
    CHECK(stable && stable->version == "0.56.0" && stable->assetUrl == "u1");
    const auto test = dnd::parseNewestRelease(json, "-windows-portable.zip", true);
    CHECK(test && test->version == "1.0.0-rc.2" && test->assetUrl == "u2" && test->pageUrl == "rc2");
    CHECK(!dnd::parseNewestRelease("{}", "-windows-portable.zip", true));
    CHECK(dnd::isTestBuild("1.0.0-rc.1") && !dnd::isTestBuild("1.0.0"));
    CHECK(dnd::isDevelopmentBuild("2.0.0-dev") && !dnd::isTestBuild("2.0.0-dev"));
    CHECK(!dnd::isDevelopmentBuild("2.0.0-rc.5") && !dnd::isDevelopmentBuild("2.0.0"));
    // The single latest-release reply still skips pre-releases.
    CHECK(!dnd::parseLatestRelease(R"({"tag_name": "v1.0.0-rc.1", "prerelease": true})", ".zip"));
}
