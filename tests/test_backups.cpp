#include "test_framework.h"

#include "core/backups.h"
#include "core/sha256.h"
#include "core/storage.h"
#include "core/text_diff.h"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace {
constexpr long long kDay = 86400, kNow = 1'800'000'000;

std::string freshDir(const std::string& name) {
    fs::remove_all(name);
    fs::create_directories(name);
    return fs::absolute(name).u8string();
}
dnd::BackupVersion version(const std::string& vault, const std::string& file, long long time,
                           const std::string& why = "") {
    dnd::BackupVersion v;
    v.vault = vault, v.file = file, v.time = time, v.why = why;
    return v;
}
std::string shown(const std::vector<dnd::DiffLine>& lines) {
    std::string out;
    for (const auto& l : lines)
        out += (l.kind == dnd::DiffLine::Kind::Same      ? " " + l.text
                : l.kind == dnd::DiffLine::Kind::Removed ? "-" + l.text
                : l.kind == dnd::DiffLine::Kind::Added   ? "+" + l.text
                                                         : "~" + std::to_string(l.skipped)) +
               "|";
    return out;
}
} // namespace

TEST(sha256_known_answers) {
    CHECK(dnd::sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(dnd::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(dnd::sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(dnd::sha256(std::string(1'000'000, 'a')) ==
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(diff_lines) {
    CHECK(dnd::diffLines("a\nb\n", "a\nb\n").empty() && dnd::diffLines("a\r\nb", "a\nb\n").empty());
    CHECK(shown(dnd::diffLines("a\nb\nc\n", "a\nx\nc\n")) == " a|-b|+x| c|");
    CHECK(shown(dnd::diffLines("1\n2\n3\n4\n5\n6\n7\n8\n9\n", "1\n2\n3\n4\n5\n6\n7\n8\nnine\n")) ==
          "~6| 7| 8|-9|+nine|");
    CHECK(shown(dnd::diffLines("", "new\n")) == "+new|" && shown(dnd::diffLines("old\n", "")) == "-old|");
    CHECK(shown(dnd::diffLines("a\n1\n2\n3\n4\n5\nz\n", "A\n1\n2\n3\n4\n5\nZ\n", 1)) == "-a|+A| 1|~3| 5|-z|+Z|");
}

TEST(backups_which_ones_stay) {
    std::vector<long long> times;
    for (int d = 0; d < 250; ++d) times.push_back(kNow - d * kDay);
    const auto keep = dnd::backupsToKeep(times, kNow);
    for (int d = 0; d <= 30; ++d) CHECK(keep[static_cast<std::size_t>(d)]);
    const auto older = std::count(keep.begin() + 31, keep.end(), true);
    CHECK(older >= 22 && older <= 23); // one a week from day 31 to 183
    CHECK(!keep[184] && !keep[249]);
    // The same answer the next day: thinning never drops a kept week's only one.
    std::vector<long long> left;
    for (std::size_t i = 0; i < times.size(); ++i)
        if (keep[i]) left.push_back(times[i]);
    const auto again = dnd::backupsToKeep(left, kNow);
    CHECK(std::count(again.begin(), again.end(), true) == static_cast<long>(left.size()));

    CHECK(!dnd::shouldKeepVersion(1000, 1299, false) && dnd::shouldKeepVersion(1000, 1300, false));
    CHECK(dnd::shouldKeepVersion(1000, 1001, true) && dnd::shouldKeepVersion(0, kNow, false));
    CHECK(dnd::shouldKeepVersion(2000, 1000, false));
}

TEST(backups_settings_have_no_token) {
    const std::string conf = "# DnD App\ntheme_id=light\ncloud_token=TOKEN\ncloud_sync_key=SYNCKEY\nwindow_x=5\n"
                             "vault_path=/home/x\nbackup_dir=/b\nzoom=\n";
    const std::string kept = dnd::settingsForBackup(conf);
    CHECK(kept == "theme_id=light\ncloud_sync_key=SYNCKEY\nzoom=\n");
    CHECK(dnd::settingsLike("animations=1\ntheme_id=dark\ncloud_token=T\n", kept) == "theme_id=dark\n");
    CHECK(dnd::settingsToShow(kept) == "theme_id=light\ncloud_sync_key=(hidden)\nzoom=\n");
}

TEST(backups_versions) {
    const std::string dir = freshDir("test_backups") + "/store";
    dnd::BackupStore store;
    std::string error;
    CHECK(!store.open(dir, false, &error) && !error.empty() && !fs::exists(dir));
    CHECK(store.open(dir, true, &error));
    CHECK(store.keep(version("/v/Vault", "vault/A.json", 100), "one"));
    CHECK(store.keep(version("/v/Vault", "vault/A.json", 200), "two!"));
    CHECK(store.keep(version("/v/Vault", "vault/A.json", 300), "two!")); // nothing new
    CHECK(store.keep(version("/v/Vault", "vault/B.json", 400, "delete"), "one"));
    CHECK(store.keep(version("/v/Other", "vault/A.json", 500), "else"));
    CHECK(store.keep(version("", "app/dice.txt", 600), "2d6"));
    CHECK(store.used() == 3 + 4 + 4 + 3);

    dnd::BackupStore again; // from the disk, with a line cut off by a crash
    CHECK(dnd::writeFileAtomic(dir + "/versions.jsonl", *dnd::readFile(dir + "/versions.jsonl") + "{\"t\": 7"));
    CHECK(again.open(dir, false));
    const auto h = again.history("/v/Vault", "vault/A.json");
    CHECK(h.size() == 2 && h[0].time == 200 && again.read(h[0].hash) == "two!" && again.read(h[1].hash) == "one");
    CHECK(again.history("/v/Vault", "vault/B.json").at(0).why == "delete");
    CHECK((again.files("/v/Vault") == std::vector<std::string>{"app/dice.txt", "vault/A.json", "vault/B.json"}));
    CHECK(again.lastKept("/v/Vault", "vault/A.json") == 200 && again.used() == store.used());
    // The vault's folder moved: found by its name, unless a vault of that name is still where it was.
    CHECK(again.history("/elsewhere/Vault", "vault/A.json").size() == 2);
    CHECK(again.history("/elsewhere/Nope", "vault/A.json").empty());
    // A damaged content is never given back.
    CHECK(dnd::writeFileAtomic(again.objectPath(h[0].hash), "twO!"));
    CHECK(!again.read(h[0].hash) && !again.read("../../etc/passwd") && again.objectPath("nope").empty());
    // The drive goes away.
    fs::remove_all(dir);
    CHECK(!store.keep(version("/v/Vault", "vault/A.json", 700), "three", &error) && !fs::exists(dir));
}

TEST(backups_snapshot_compare_restore) {
    const std::string vaultDir = freshDir("test_backups_vault"), config = freshDir("test_backups_config");
    const std::string camp = "Reach/Campaigns/Bell", elm = camp + "/DnD Toolbox/Characters/Elm.json";
    const auto w = [&](const std::string& path, const std::string& text) {
        CHECK(dnd::writeFileAtomic(vaultDir + "/" + path, text));
    };
    fs::create_directories(vaultDir + "/.obsidian");
    w(elm, "{\"hp\": 9, \"playerToken\": \"OLD\"}");
    w(camp + "/DnD Toolbox/Maps/cave.png", "picture");
    w(camp + "/DnD Toolbox/.hidden", "x");
    w(camp + "/Sessions/One.md", "---\ntags:\n  - dnd/session\n---\nLive\n");
    w(camp + "/Plans.md", "Not the app's");
    w("Reach/Timeline.md", "- born\n");
    w("Reach/DnD Toolbox/Homebrew.json", "{}");
    CHECK(dnd::writeFileAtomic(config + "/settings.conf", "theme_id=light\ncloud_token=TOKEN\n"));
    CHECK(dnd::writeFileAtomic(config + "/dice_macros.txt", "Fireball = 8d6"));
    dnd::VaultIndex vault;
    CHECK(vault.open(vaultDir));
    auto sources = dnd::backupSources(&vault, {camp}, config);
    std::vector<std::string> names;
    for (const auto& s : sources) names.push_back(s.file);
    CHECK((names == std::vector<std::string>{"app/dice_macros.txt", "app/settings.conf", "vault/" + elm,
                                             "vault/" + camp + "/DnD Toolbox/Maps/cave.png",
                                             "vault/" + camp + "/Sessions/One.md",
                                             "vault/Reach/DnD Toolbox/Homebrew.json", "vault/Reach/Timeline.md"}));

    const std::string dir = freshDir("test_backups");
    dnd::BackupStore store;
    CHECK(store.open(dir, true));
    CHECK(store.snapshot(vaultDir, sources, kNow, false));
    const auto used = store.used();
    CHECK(store.snapshot(vaultDir, sources, kNow + kDay, false) && store.used() == used); // nothing twice
    for (const auto& e : fs::recursive_directory_iterator(dir))
        if (e.is_regular_file()) CHECK(dnd::readFile(e.path().u8string())->find("TOKEN") == std::string::npos);
    dnd::BackupStore again;
    CHECK(again.open(dir, false));
    const auto all = again.snapshots(vaultDir);
    CHECK(all.size() == 2 && all[0].time == kNow + kDay && all[0].files.size() == 7);
    CHECK(dnd::compareSnapshot(again, all[0], sources, vaultDir, config).empty());

    w(elm, "{\"hp\": 2, \"playerToken\": \"NEW\"}");
    fs::remove(vaultDir + "/" + camp + "/DnD Toolbox/Maps/cave.png");
    w(camp + "/DnD Toolbox/Characters/New.json", "{}");
    CHECK(dnd::writeFileAtomic(config + "/settings.conf", "theme_id=dark\ncloud_token=OTHER\n"));
    sources = dnd::backupSources(&vault, {camp}, config);
    const auto items = dnd::compareSnapshot(again, all[1], sources, vaultDir, config);
    CHECK(items.size() == 4);
    using State = dnd::RestoreItem::State;
    CHECK(items[0].file == dnd::kSettingsBackup && items[0].state == State::Changed);
    CHECK(items[1].file == "vault/" + elm && items[1].state == State::Changed && items[1].chosen);
    CHECK(items[2].state == State::Newer && !items[2].chosen && items[2].hash.empty());
    CHECK(items[3].state == State::Missing);

    // Restoring says why, so the text it replaces is kept; the player's link of today stays.
    std::string reason;
    dnd::setFileKeeper([&](const std::string&, const std::string* now, dnd::FileChange, const std::string& why) {
        CHECK(now);
        reason = why;
    });
    CHECK(dnd::restoreBackup(again, items[1].hash, dnd::backupTarget(items[1].file, vaultDir, config)));
    dnd::setFileKeeper(nullptr);
    CHECK(reason == "restore");
    const std::string back = *dnd::readFile(vaultDir + "/" + elm);
    CHECK(back.find("\"hp\": 9") != std::string::npos && back.find("NEW") != std::string::npos);
    CHECK(dnd::restoreBackup(again, items[3].hash, dnd::backupTarget(items[3].file, vaultDir, config)));
    CHECK(dnd::readFile(vaultDir + "/" + camp + "/DnD Toolbox/Maps/cave.png") == "picture");
    std::string error;
    CHECK(!dnd::restoreBackup(again, std::string(64, 'a'), vaultDir + "/x", &error) && !fs::exists(vaultDir + "/x"));
    for (const char* bad : {"vault/../x", "vault/.obsidian/x", "app//etc/x", "x", "vault/"})
        CHECK(dnd::backupTarget(bad, vaultDir, config).empty());
}

TEST(backups_prune_and_limit) {
    const std::string dir = freshDir("test_backups");
    dnd::BackupStore store;
    CHECK(store.open(dir, true));
    const std::string big(1000, 'x');
    for (int i = 0; i < 10; ++i) CHECK(store.keep(version("/v", "vault/A", kNow - 100 + i), big + std::to_string(i)));
    CHECK(store.keep(version("/v", "vault/Old", kNow - 200 * kDay), "old"));
    const std::string source = freshDir("test_backups_config") + "/f.txt";
    CHECK(dnd::writeFileAtomic(source, big + "0")); // shares the oldest version's content
    CHECK(store.snapshot("/v", {{"vault/A", source}}, kNow, false));
    store.prune(kNow, 0);
    CHECK(store.history("/v", "vault/Old").empty() && store.used() == 10 * 1001);

    const auto oldest = store.history("/v", "vault/A").back().hash;
    const std::string pinned = store.history("/v", "vault/A")[7].hash;
    store.prune(kNow, 5005, {pinned});
    CHECK(store.used() <= 5005 && store.read(pinned));
    CHECK(store.snapshots("/v").size() == 1); // the newest snapshot stays, and what it needs
    CHECK(store.read(store.snapshots("/v")[0].files.at("vault/A").hash) == big + "0");
    store.prune(kNow, 1, {});
    CHECK(store.used() == 1001 && store.snapshots("/v").size() == 1);
    dnd::BackupStore again;
    CHECK(again.open(dir, false) && again.used() == 1001 && again.files("/v").size() == 1);

    const std::string to = fs::absolute("test_backups_moved").u8string();
    fs::remove_all(to);
    CHECK(again.moveTo(to) && again.dir() == to && again.used() == 1001 && !fs::exists(dir));
    CHECK(again.keep(version("/v", "vault/A", kNow + 1), "after the move") && again.used() > 1001);
}
