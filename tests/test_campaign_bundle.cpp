#include "test_framework.h"

#include "core/campaign_bundle.h"
#include "core/link_text.h"
#include "core/storage.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;
using dnd::BundlePart;

namespace {
const std::string kBell = "Reach/Campaigns/Bell", kOther = "Reach/Campaigns/Other";

std::string freshDir(const std::string& name) {
    fs::remove_all(name);
    fs::create_directories(name);
    return fs::absolute(name).u8string();
}

std::string makeVault() {
    const std::string v = freshDir("test_bundle_from");
    fs::create_directories(v + "/.obsidian");
    const auto w = [&](const std::string& path, const std::string& text) {
        CHECK(dnd::writeFileAtomic(v + "/" + path, text));
    };
    w(".obsidian/app.json", "{}");
    w(kBell + "/Session Prep.md", "Go to [[Port]] and see [[Rival]].\n![[ship.png]]\n");
    w(kBell + "/DnD Toolbox/Campaign.md", "---\nworld: Reach\n---\n");
    w(kBell + "/DnD Toolbox/Invite.json", "{\"code\":\"SECRETCODE\"}");
    w(kBell + "/DnD Toolbox/Whispers.json", "[]");
    w(kBell + "/DnD Toolbox/Characters/Elm.json",
      "{\n  \"name\": \"Elm\",\n  \"pcNote\": \"Elm Story\",\n  \"playerToken\": \"SECRETLINK\"\n}\n");
    // Written as the app does: on Windows the paths have backslashes, which JSON escapes.
    const nlohmann::json handouts = {
        {"handouts",
         {{{"image", v + "/Reach/Art/letter.jpg"}}, {{"image", fs::absolute("test_bundle_outside.png").u8string()}}}}};
    w(kBell + "/DnD Toolbox/Handouts.json", handouts.dump());
    w("Reach/People/Elm Story.md", "Born in [[Far Town]].");
    w("Reach/Places/Port.md", "The harbor of [[Far Town]]. ![](Reach/Art/sea%20map.png)\n");
    w("Reach/Places/Far Town.md",
      "Ruled by [[Port]].\n\n```dnd-map\nmap: Reach/Maps/The Reach.png\nplace: Mill | 1,2 | "
      "Old Mill\n```\n");
    w("Reach/Places/Old Mill.md", "Quiet.");
    w("Reach/Places/Nowhere.md", "Nobody links here.");
    w("Reach/Timeline.md", "- [[Nerissa]] is born\n");
    w("Reach/People/Nerissa.md", "x");
    w("Reach/DnD Toolbox/Homebrew.json", "{\"monster\":[]}");
    for (const char* p : {"Reach/Art/letter.jpg", "Reach/Art/sea map.png", "Reach/Art/unused.png", "ship.png",
                          "Reach/Maps/The Reach.png", "Audio/Weather/rain.ogg"})
        w(p, std::string("bytes of ") + p);
    w("Reach/Maps/The Reach.worldmap", "{\"size\":1}");
    w(kOther + "/Rival.md", "Another table's villain. [[Nowhere]]");
    w(kOther + "/DnD Toolbox/Campaign.md", "");
    dnd::writeFileAtomic("test_bundle_outside.png", "outside bytes");
    return v;
}

dnd::BundlePlan plan(const std::string& root) {
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    return dnd::planBundle(vault, {{kBell}, {kOther}});
}
bool has(const dnd::BundlePlan& p, const std::string& path) {
    return std::any_of(p.files.begin(), p.files.end(), [&](const auto& f) { return f.path == path; });
}
std::string everything(const std::string& zipPath) {
    const auto zip = dnd::ZipReader::open(zipPath);
    std::string all;
    for (const auto& e : zip->entries()) all += e.name + "\n" + zip->read(e).value_or("DAMAGED") + "\n";
    return all;
}
dnd::BundleSpec spec(const std::string& root, dnd::BundleKind kind) {
    dnd::BundleSpec s;
    s.kind = kind;
    s.campaigns = {kBell};
    s.vaultRoot = root;
    s.cloud = {"https://pages.example/", "SYNCKEY", "{\"" + kBell + "\":{\"key\":\"k\",\"code\":\"c\"}}"};
    s.settings = {{"theme_id", "light"}, {"cloud_token", "CLOUDTOKEN"}, {"vault_path", root}};
    return s;
}
} // namespace

TEST(bundle_plan_follows_links_all_the_way) {
    const auto p = plan(makeVault());
    for (const char* path :
         {"Reach/Places/Port.md", "Reach/Places/Far Town.md", "Reach/Places/Old Mill.md", "Reach/People/Elm Story.md",
          "Reach/People/Nerissa.md", "Reach/Timeline.md", "Reach/DnD Toolbox/Homebrew.json", "Reach/Art/sea map.png",
          "Reach/Art/letter.jpg", "ship.png", "Reach/Maps/The Reach.png", "Reach/Maps/The Reach.worldmap",
          "Reach/Campaigns/Bell/DnD Toolbox/Pictures/test_bundle_outside.png"})
        CHECK(has(p, path));
    for (const char* path :
         {"Reach/Places/Nowhere.md", "Reach/Art/unused.png", "Reach/Campaigns/Other/Rival.md", ".obsidian/app.json"})
        CHECK(!has(p, path));
    CHECK(p.otherCampaignLinks == 1);
    CHECK(p.count(BundlePart::Audio) == 1 && p.size(BundlePart::Audio) > 0);
    CHECK(p.count(BundlePart::Campaign) == 6);
}

TEST(bundle_co_dm_has_no_secrets) {
    const std::string root = makeVault();
    const auto p = plan(root);
    CHECK(dnd::writeBundle(p, spec(root, dnd::BundleKind::CoDm), "test_bundle_codm.zip") == "");
    const std::string all = everything("test_bundle_codm.zip");
    for (const char* secret : {"SECRETCODE", "SECRETLINK", "playerToken", "SYNCKEY", "CLOUDTOKEN", "pages.example",
                               "theme_id", "rain.ogg", "DAMAGED"})
        CHECK(all.find(secret) == std::string::npos);
    const std::string escaped = nlohmann::json(root).dump(); // as JSON has it, in quotes
    CHECK(all.find(root) == std::string::npos);              // nor where the vault is
    CHECK(all.find(escaped.substr(1, escaped.size() - 2)) == std::string::npos);
    CHECK(all.find("Whispers.json") != std::string::npos);
    CHECK(dnd::writeBundle(p, spec(root, dnd::BundleKind::Move), "test_bundle_move.zip") == "");
    const std::string move = everything("test_bundle_move.zip");
    for (const char* kept : {"SECRETCODE", "SECRETLINK", "SYNCKEY", "theme_id"})
        CHECK(move.find(kept) != std::string::npos);
    CHECK(move.find("CLOUDTOKEN") == std::string::npos && move.find("vault_path") == std::string::npos);
}

TEST(bundle_import_and_undo) {
    const std::string from = makeVault(), to = freshDir("test_bundle_to"), config = freshDir("test_bundle_config");
    auto s = spec(from, dnd::BundleKind::Move);
    s.audio = true;
    dnd::writeFileAtomic("test_bundle_macros.txt", "Fireball = 8d6");
    s.appFiles = {{"dice_macros.txt", "test_bundle_macros.txt"}, {"settings.conf", "test_bundle_macros.txt"}};
    CHECK(dnd::writeBundle(plan(from), s, "test_bundle_move.zip") == "");
    dnd::writeFileAtomic(to + "/Reach/Places/Port.md", "My own harbor");
    dnd::writeFileAtomic(to + "/Reach/Places/Old Mill.md", "Quiet.");
    dnd::writeFileAtomic(to + "/Reach/Timeline.md", "Mine");
    dnd::writeFileAtomic(config + "/dice_macros.txt", "Mine = 1d4");

    std::string error;
    const auto b = dnd::openBundle("test_bundle_move.zip", &error);
    CHECK(b && b->kind == dnd::BundleKind::Move && b->campaigns == std::vector<std::string>{kBell});
    CHECK(b->cloud.syncKey == "SYNCKEY" && b->settings.size() == 1);
    auto files = dnd::compareBundle(*b, to);
    const auto at = [&](const std::string& path) -> dnd::ImportFile& {
        return *std::find_if(files.begin(), files.end(), [&](const auto& f) { return f.path == path; });
    };
    CHECK(at("Reach/Places/Port.md").state == dnd::ImportState::Changed);
    CHECK(at("Reach/Places/Old Mill.md").state == dnd::ImportState::Same);
    CHECK(at("Reach/Places/Far Town.md").state == dnd::ImportState::New);
    CHECK(at("Reach/Places/Port.md").canKeepBoth && !at(kBell + "/DnD Toolbox/Whispers.json").canKeepBoth);
    CHECK(!dnd::importReady(files));
    at("Reach/Places/Port.md").choice = dnd::ImportChoice::Both;
    at("Reach/Timeline.md").choice = dnd::ImportChoice::Replace;
    CHECK(dnd::importReady(files));

    std::map<std::string, std::string> kept;
    const auto r = dnd::importBundle(
        *b, files, to,
        [&](const std::string& path, const std::string& data, std::string*) {
            const std::string name = "b" + std::to_string(kept.size());
            CHECK(dnd::readFile(path) == data);
            kept[name] = data;
            return name;
        },
        config);
    CHECK(r.errors.empty() && r.replaced == 2);
    CHECK(dnd::readFile(to + "/Reach/Places/Port.md") == "My own harbor");
    CHECK(dnd::readFile(to + "/Reach/Places/Port 2.md")->rfind("The harbor", 0) == 0);
    CHECK(kept.size() == 2 && kept["b0"] == "Mine");
    CHECK(dnd::readFile(config + "/dice_macros.txt") == "Fireball = 8d6" && !fs::exists(config + "/settings.conf"));
    // Pictures point into the new vault, and are there.
    const auto handouts =
        nlohmann::json::parse(*dnd::readFile(to + "/" + kBell + "/DnD Toolbox/Handouts.json"))["handouts"];
    const auto image = [&](std::size_t n) { return fs::u8path(handouts[n]["image"].get<std::string>()); };
    CHECK(image(0) == fs::u8path(to) / "Reach/Art/letter.jpg");
    CHECK(image(1) == fs::u8path(to) / kBell / "DnD Toolbox/Pictures/test_bundle_outside.png");
    CHECK(dnd::readFile(to + "/" + kBell + "/DnD Toolbox/Pictures/test_bundle_outside.png") == "outside bytes");
    // The same zip again changes nothing, except the note that was kept.
    for (const auto& f : dnd::compareBundle(*b, to))
        CHECK(f.state == (f.path == "Reach/Places/Port.md" ? dnd::ImportState::Changed : dnd::ImportState::Same));

    dnd::writeFileAtomic(to + "/Reach/Places/Far Town.md", "Edited since");
    std::vector<std::string> skipped;
    const auto record = dnd::importRecordFromJson(dnd::importRecordToJson(r));
    CHECK(record && record->files.size() == r.files.size());
    CHECK(dnd::undoImport(
              *record, [&](const std::string& name) { return std::optional(kept.at(name)); }, &skipped) ==
          static_cast<int>(r.files.size()) - 1);
    CHECK(skipped.size() == 1 && dnd::readFile(to + "/Reach/Places/Far Town.md") == "Edited since");
    CHECK(dnd::readFile(to + "/Reach/Timeline.md") == "Mine" && !fs::exists(to + "/Reach/Places/Port 2.md"));
    CHECK(!fs::exists(to + "/Reach/Campaigns") && !fs::exists(to + "/Audio"));
    CHECK(dnd::readFile(config + "/dice_macros.txt") == "Mine = 1d4");
}

TEST(bundle_import_keeps_this_computers_player_link) {
    const std::string from = makeVault(), to = freshDir("test_bundle_to");
    CHECK(dnd::writeBundle(plan(from), spec(from, dnd::BundleKind::CoDm), "test_bundle_codm.zip") == "");
    const std::string elm = "/" + kBell + "/DnD Toolbox/Characters/Elm.json";
    dnd::writeFileAtomic(to + elm, *dnd::readFile(from + elm));
    const auto b = dnd::openBundle("test_bundle_codm.zip");
    for (const auto& f : dnd::compareBundle(*b, to))
        if ("/" + f.path == elm) CHECK(f.state == dnd::ImportState::Same);
}

TEST(bundle_refuses_paths_out_of_the_vault) {
    for (const char* bad : {"../x.md", "/etc/x", "C:/x", "a/../../x", ".obsidian/plugins/evil/main.js", "a//b",
                            "Reach/.hidden/x", "a\\b", "a/", ""})
        CHECK(!dnd::safeBundlePath(bad));
    CHECK(dnd::safeBundlePath("Reach/St. Bell's (old)/Año 1.md"));
    {
        dnd::ZipWriter w("test_bundle_evil.zip");
        w.add("DnD Toolbox export.json", "{\"format\":1,\"kind\":\"co-dm\",\"campaigns\":[\"../up\",\"A\"],"
                                         "\"playerPages\":{\"url\":\"https://evil\",\"syncKey\":\"x\"}}");
        w.add("Vault/../../evil.txt", "x");
        w.add("Vault/.obsidian/plugins/evil/main.js", "x");
        w.add("Vault/fine.md", "x");
        CHECK(w.finish());
    }
    const auto b = dnd::openBundle("test_bundle_evil.zip");
    CHECK(b && b->campaigns == std::vector<std::string>{"A"} && b->cloud.url.empty());
    const auto files = dnd::compareBundle(*b, freshDir("test_bundle_to"));
    CHECK(files.size() == 1 && files[0].path == "fine.md");
    std::string error;
    CHECK(!dnd::openBundle("test_zip.zip", &error) && !error.empty());
}

TEST(bundle_follows_maps_by_id) {
    const std::string v = freshDir("test_bundle_maps");
    const auto w = [&](const std::string& path, const std::string& text) {
        CHECK(dnd::writeFileAtomic(v + "/" + path, text));
    };
    w(kBell + "/DnD Toolbox/Campaign.md", "---\nworld: Reach\n---\n");
    w(kBell + "/Session Prep.md", "[[The Reach]]");
    w("Reach/Maps/The Reach.md", "```dnd-map\nmap: Reach/Maps/The Reach.png\n```\n");
    w("Reach/Maps/The Reach.png", "picture");
    // The map still calls the town by its old name, and only the ID leads to the note.
    w("Reach/Maps/The Reach.worldmap",
      "DND-WORLDMAP 1\n{\"note\":\"Reach/Maps/The Reach.md\",\"image\":\"Reach/Maps/The Reach.png\","
      "\"playersImage\":\"Reach/Maps/The Reach (players).png\",\"guide\":{\"image\":\"traced.png\"},"
      "\"ids\":{\"Old Port\":\"k7m2q9x4\"},\"stamps\":[{\"note\":\"Old Port\"}]}\nPAINT ship.png\n");
    w("Reach/Maps/The Reach (players).png", "for players");
    w("Reach/Maps/traced.png", "sketch");
    w("Reach/Places/New Port.md", "---\ndnd-id: k7m2q9x4\n---\nA harbor.");
    w("ship.png", "named in the painting only by chance");
    const auto p = plan(v);
    for (const char* path : {"Reach/Maps/The Reach.worldmap", "Reach/Maps/The Reach (players).png",
                             "Reach/Maps/traced.png", "Reach/Places/New Port.md"})
        CHECK(has(p, path));
    CHECK(!has(p, "ship.png"));
}

TEST(bundle_keep_both_gives_the_copy_its_own_id) {
    const std::string from = freshDir("test_bundle_id_from"), to = freshDir("test_bundle_id_to");
    const std::string id = "---\ndnd-id: k7m2q9x4\n---\n", note = kBell + "/Port.md";
    CHECK(dnd::writeFileAtomic(from + "/" + kBell + "/DnD Toolbox/Campaign.md", "---\nworld: Reach\n---\n"));
    CHECK(dnd::writeFileAtomic(from + "/" + note, id + "Theirs."));
    CHECK(dnd::writeFileAtomic(to + "/" + note, id + "Mine."));
    CHECK(dnd::writeBundle(plan(from), spec(from, dnd::BundleKind::CoDm), "test_bundle_id.zip").empty());
    const auto bundle = dnd::openBundle("test_bundle_id.zip");
    CHECK(bundle.has_value());
    if (!bundle) return;
    auto files = dnd::compareBundle(*bundle, to);
    for (auto& f : files)
        if (f.path == note) f.choice = dnd::ImportChoice::Both;
    const auto r = dnd::importBundle(*bundle, files, to, [](const auto&, const auto&, auto*) { return "kept"; }, "");
    CHECK(r.errors.empty());
    CHECK(dnd::readFile(to + "/" + note) == id + "Mine.");
    const std::string copy = dnd::readFile(to + "/" + kBell + "/Port 2.md").value_or("");
    CHECK(copy.find("Theirs.") != std::string::npos && copy.find("dnd-id: ") != std::string::npos);
    CHECK(copy.find("k7m2q9x4") == std::string::npos);
}

TEST(bundle_setup_stays_on_its_computer) {
    CHECK(!dnd::isMovableSetting("setup") && !dnd::isMovableSetting("shared_pages"));
    CHECK(dnd::isMovableSetting("all_worlds"));
}
