#include "test_framework.h"

#include "core/note_ids.h"
#include "core/rng.h"
#include "core/storage.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
std::string read(const fs::path& path) { return dnd::readFile(path.string()).value_or(""); }
} // namespace

TEST(world_settings_kept) {
    CHECK(dnd::worldSettingsPath("W") == "W/DnD Toolbox/World.json" &&
          dnd::worldSettingsPath("") == "DnD Toolbox/World.json");
    CHECK(!dnd::parseWorldSettings("").noteIds && !dnd::parseWorldSettings("[1]").noteIds);
    auto s = dnd::parseWorldSettings("{\"noteIds\":false,\"newer\":{\"a\":1}}");
    s.noteIds = true;
    const std::string text = dnd::serializeWorldSettings(s);
    CHECK(dnd::parseWorldSettings(text).noteIds && text.find("newer") != std::string::npos);
}

TEST(note_ids_given_and_backed_up) {
    const fs::path root = "test_note_ids_vault", backup = "test_note_ids_backup";
    fs::remove_all(root);
    fs::remove_all(backup);
    write(root / "W/Places/Port.md", "# Port\n");
    write(root / "W/Places/Broken.md", "---\ntags: [x]\nnever closed\n");
    write(root / "W/Campaigns/C/Sessions/1.md", "---\r\ndate: 1\r\n---\r\nx");
    write(root / "W/Campaigns/C/DnD Toolbox/Campaign.md", "---\na: 1\n---\n");
    write(root / "W/Templates/NPC.md", "x");
    write(root / "Rules/Rest.md", "x");
    write(root / "V/Other.md", "x");
    write(root / "W/Has.md", "---\ndnd-id: ahas1111\n---\n");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    const dnd::WorldScope scope{"W", {"V", "W"}};
    const auto plan = dnd::planNoteIds(vault, scope, {});
    CHECK(plan.give == std::vector<std::string>({"W/Campaigns/C/Sessions/1.md", "W/Places/Port.md"}));
    CHECK(plan.cannot == std::vector<std::string>({"W/Places/Broken.md"}));
    dnd::Rng rng(3);
    dnd::NoteIdWork work;
    auto paths = plan.give;
    paths.push_back("W/Gone.md");
    const auto done = dnd::giveNoteIds(root.string(), paths, {"ahas1111"}, backup.string(), rng, work);
    CHECK(done.given == 2 && done.error.empty() && done.skipped == std::vector<std::string>{"W/Gone.md"} &&
          work.done == 3);
    CHECK(read(backup / "W/Places/Port.md") == "# Port\n");
    CHECK(vault.refresh());
    const auto* port = vault.find("W/Places/Port.md");
    CHECK(port && dnd::validNoteId(port->id) &&
          read(root / "W/Places/Port.md") == "---\ndnd-id: " + port->id + "\n---\n# Port\n");
    CHECK(dnd::planNoteIds(vault, scope, {}).give.empty());
    // A vault with one world, at its top.
    CHECK(dnd::noteTakesId("Places/A.md", {}) && !dnd::noteTakesId("Templates/A.md", {}));
    work.stop = true;
    CHECK(dnd::giveNoteIds(root.string(), paths, {}, backup.string(), rng, work).given == 0);
    fs::remove_all(root);
    fs::remove_all(backup);
}

TEST(notes_known_by_id) {
    const fs::path root = "test_note_ids_known";
    fs::remove_all(root);
    const std::string port = "---\ndnd-id: aport111\n---\n";
    write(root / "W/Port.md", port);
    write(root / "W/Map.md",
          "[[Port|the port]] [[W/Port]] [[Nobody]]\n```leaflet\nimage: [[A.png]]\nmarker: a, 1, 2, [[Port]]\n```\n"
          "```dnd-map\nmap: A.png\nplace: X | 1,2 | Port\nid: aport111 | Port\n```\n");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    dnd::KnownNotes known;
    CHECK(dnd::learnKnownNotes(vault, known) && !dnd::learnKnownNotes(vault, known));
    CHECK(dnd::renamedLinks(vault, known).empty());

    // A copy: the one it was seen in keeps the ID.
    write(root / "A/Port copy.md", port);
    vault.refresh();
    CHECK(!dnd::learnKnownNotes(vault, known) && known["aport111"].path == "W/Port.md");
    CHECK(dnd::planNoteIds(vault, {}, known).give == std::vector<std::string>({"A/Port copy.md", "W/Map.md"}));
    fs::remove(root / "A/Port copy.md");

    // Two with an ID this computer never saw: the user says whose it is.
    write(root / "A/B.md", "---\ndnd-id: abothab1\n---\n");
    write(root / "A/C.md", "---\ndnd-id: abothab1\n---\n");
    vault.refresh();
    CHECK(!dnd::learnKnownNotes(vault, known));
    CHECK(dnd::sharedNoteIds(vault, known).at("abothab1") == std::vector<std::string>({"A/B.md", "A/C.md"}));
    auto told = known;
    told["abothab1"].path = "A/C.md";
    CHECK(dnd::sharedNoteIds(vault, told).empty());
    CHECK(dnd::planNoteIds(vault, {}, told).give == std::vector<std::string>({"A/B.md", "W/Map.md"}));
    fs::remove(root / "A/B.md");
    fs::remove(root / "A/C.md");

    // Renamed outside the app, twice.
    fs::rename(root / "W/Port.md", root / "W/Haven.md");
    vault.refresh();
    CHECK(dnd::learnKnownNotes(vault, known));
    fs::rename(root / "W/Haven.md", root / "W/Harbor.md");
    vault.refresh();
    CHECK(dnd::learnKnownNotes(vault, known) &&
          known["aport111"].former == std::vector<std::string>({"W/Port", "W/Haven"}));
    const auto* note = dnd::formerlyCalled(vault, known, "port");
    CHECK(note && note->path == "W/Harbor.md" && dnd::formerlyCalled(vault, known, "W/Haven") == note);
    CHECK(!dnd::formerlyCalled(vault, known, "Nobody") && !dnd::formerlyCalled(vault, known, ""));
    const auto fixed = dnd::renamedLinks(vault, known);
    CHECK(fixed.size() == 1 && fixed.at("W/Map.md") ==
                                   "[[Harbor|the port]] [[Harbor]] [[Nobody]]\n```leaflet\nimage: [[A.png]]\n"
                                   "marker: a, 1, 2, [[Harbor]]\n```\n```dnd-map\nmap: A.png\n"
                                   "place: X | 1,2 | Harbor\nid: aport111 | Harbor\n```\n");
    // Another note is called that now: links mean it, but for the one with the ID.
    write(root / "W/Port.md", "new");
    vault.refresh();
    const std::string now = dnd::renamedLinks(vault, known).at("W/Map.md");
    CHECK(now.find("[[Port|the port]]") == 0 && now.find("| Harbor\n") != std::string::npos);

    const dnd::NoteIdMemory memory{known, {"W"}};
    const auto back = dnd::parseNoteIdMemory(dnd::serializeNoteIdMemory(memory));
    CHECK(back.later == memory.later && back.known.size() == 1 &&
          back.known.at("aport111").former == known["aport111"].former);
    CHECK(dnd::parseNoteIdMemory("nonsense").known.empty());
    fs::remove_all(root);
}
