#include "test_framework.h"

#include "core/note.h"
#include "core/storage.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {
// Shapes taken from a real vault: Templater NPC template and a session note.
const char* kNpc = "---\ntags:\n  - npc\n---\n# <% tp.file.title %>\n\n## Character Info\n\nRace: \n";
const char* kSession = "---\ndate: 2026-04-26 \ngroup: HP\nsession: 15\ntags: \n\t- dnd/session \n--- \n\n"
                       "> [!abstract] Navigation \n> **Previous:** N/A\n";
} // namespace

TEST(note_parses_obsidian_frontmatter) {
    const auto npc = dnd::Note::parse(kNpc);
    CHECK(npc.hasFrontmatter());
    CHECK((npc.tags() == std::vector<std::string>{"npc"}));
    CHECK(npc.body.rfind("# <% tp.file.title %>", 0) == 0);

    const auto session = dnd::Note::parse(kSession);
    CHECK(session.get("date", "") == "2026-04-26");
    CHECK(session.get("group", "") == "HP");
    CHECK(session.getInt("session", 0) == 15);
    CHECK((session.tags() == std::vector<std::string>{"dnd/session"}));
    CHECK(session.body.rfind("\n> [!abstract] Navigation", 0) == 0);
}

TEST(note_round_trips_unchanged_text) {
    for (const char* text : {kNpc, kSession}) CHECK(dnd::Note::parse(text).serialize() == text);
    const std::string noFrontmatter = "Just a note\nwith [[links]]\n";
    CHECK(dnd::Note::parse(noFrontmatter).serialize() == noFrontmatter);
    const std::string crlf = "---\r\ntitle: Elm\r\n---\r\nBody\r\n";
    CHECK(dnd::Note::parse(crlf).serialize() == crlf);
}

TEST(note_edits_keep_other_properties_verbatim) {
    auto note = dnd::Note::parse(kSession);
    note.set("session", 16);
    note.set("location", "Annabar: the Prancing Pony");
    note.setList("party", {"Elm", "Leif", "Caelum"});
    const std::string out = note.serialize();
    CHECK(out.find("date: 2026-04-26 \n") != std::string::npos);        // untouched line kept, trailing space too
    CHECK(out.find("tags: \n\t- dnd/session \n") != std::string::npos); // tab-indented list kept
    CHECK(out.find("session: 16\n") != std::string::npos);
    CHECK(out.find("location: \"Annabar: the Prancing Pony\"\n") != std::string::npos);
    CHECK(out.find("party:\n  - Elm\n  - Leif\n  - Caelum\n") != std::string::npos);
    const auto back = dnd::Note::parse(out);
    CHECK(back.get("location", "") == "Annabar: the Prancing Pony");
    CHECK(back.getList("party").size() == 3);
    CHECK(back.body == note.body);
}

TEST(note_flow_lists_quotes_and_raw_values) {
    const auto note = dnd::Note::parse("---\naliases: [Medire, \"Thorne, Medire\"]\nquote: 'it''s'\n"
                                       "stats:\n  str: 10\n  dex: 12\n# comment\n---\nbody");
    CHECK((note.getList("aliases") == std::vector<std::string>{"Medire", "Thorne, Medire"}));
    CHECK(note.get("quote", "") == "it's");
    CHECK(!note.has("stats")); // nested map is kept raw
    CHECK(note.serialize().find("stats:\n  str: 10\n  dex: 12\n# comment\n") != std::string::npos);
    const auto noFm = dnd::Note::parse("no frontmatter");
    CHECK(!noFm.hasFrontmatter() && noFm.properties().empty());
    auto created = dnd::Note::parse("Body only\n");
    created.set("dnd-toolbox", "party-member");
    CHECK(created.serialize() == "---\ndnd-toolbox: party-member\n---\nBody only\n");
}

TEST(note_yaml_scalars_quote_when_needed) {
    CHECK(dnd::yamlScalar("plain text") == "plain text");
    CHECK(dnd::yamlScalar("") == "\"\"");
    CHECK(dnd::yamlScalar("[[Elm]]") == "\"[[Elm]]\"");
    CHECK(dnd::yamlScalar("a: b") == "\"a: b\"");
    CHECK(dnd::yamlScalar("say \"hi\"") == "say \"hi\"");
    CHECK(dnd::yamlScalar("#tag") == "\"#tag\"");
}

TEST(note_versions_and_migration) {
    auto note = dnd::Note::parse("---\ndnd-toolbox: encounter\n---\n");
    CHECK(dnd::noteFormatVersion(note) == 0);
    CHECK(dnd::migrateNote(note));
    CHECK(dnd::noteFormatVersion(note) == dnd::kNoteFormatVersion);
    CHECK(!dnd::migrateNote(note));
}

TEST(storage_atomic_write_and_conflicts) {
    namespace fs = std::filesystem;
    const std::string dir = "test_storage";
    fs::remove_all(dir);
    const std::string path = dir + "/nested/note.md";
    CHECK(!dnd::fileStamp(path).exists);
    std::string error;
    CHECK(dnd::writeFileAtomic(path, "first", &error));
    CHECK(dnd::readFile(path) == std::optional<std::string>("first"));
    CHECK(!fs::exists(dir + "/nested/.note.md.dndtmp")); // temp file is gone

    const dnd::FileStamp stamp = dnd::fileStamp(path);
    CHECK(stamp.exists && stamp.size == 5);
    dnd::FileStamp updated;
    CHECK(dnd::saveIfUnchanged(path, "second!", stamp, &updated) == dnd::SaveResult::Saved);
    CHECK(updated.size == 7);
    // Someone else changes the file: saving against the old stamp is a conflict.
    std::ofstream(path, std::ios::trunc) << "changed in Obsidian";
    CHECK(dnd::saveIfUnchanged(path, "third", updated) == dnd::SaveResult::Conflict);
    CHECK(dnd::readFile(path) == std::optional<std::string>("changed in Obsidian"));
    // Creating a file that must not exist yet.
    CHECK(dnd::saveIfUnchanged(dir + "/new.md", "x", dnd::FileStamp{}) == dnd::SaveResult::Saved);
    CHECK(dnd::saveIfUnchanged(dir + "/new.md", "y", dnd::FileStamp{}) == dnd::SaveResult::Conflict);
    fs::remove_all(dir);
}

#include "core/vault.h"

TEST(storage_write_observer_and_vault_text) {
    namespace fs = std::filesystem;
    const std::string root = "test_storage_observer";
    fs::remove_all(root);
    fs::create_directories(root + "/.obsidian");
    std::vector<std::pair<std::string, std::string>> seen;
    dnd::setFileWriteObserver(
        [&](const std::string& path, const std::string& content) { seen.push_back({path, content}); });
    CHECK(dnd::writeFileAtomic(root + "/Quests.md", "standing 1"));
    dnd::setFileWriteObserver(nullptr);
    CHECK(dnd::writeFileAtomic(root + "/Other.md", "not seen"));
    CHECK(seen.size() == 1 && seen[0].second == "standing 1");
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    CHECK(vault.relativePath(vault.absolutePath("Quests.md")) == "Quests.md");
    CHECK(vault.relativePath("/elsewhere/Quests.md").empty());
    CHECK(vault.setText("Quests.md", "standing 2") && *vault.text("Quests.md") == "standing 2");
    CHECK(!vault.setText("Missing.md", "x"));
    fs::remove_all(root);
}

TEST(storage_write_capture_and_restore) {
    namespace fs = std::filesystem;
    const std::string root = "test_storage_capture";
    fs::remove_all(root);
    fs::create_directories(root);
    CHECK(dnd::writeFileAtomic(root + "/Timeline.md", "a\nb\n"));
    dnd::beginWriteCapture();
    CHECK(dnd::writeFileAtomic(root + "/Timeline.md", "a\n"));    // a delete
    CHECK(dnd::writeFileAtomic(root + "/Timeline.md", "a\nc\n")); // a second write to the same file
    CHECK(dnd::writeFileAtomic(root + "/New.md", "made"));        // a file that wasn't there
    const auto writes = dnd::endWriteCapture();
    CHECK(writes.size() == 2);
    CHECK(writes[0].before && *writes[0].before == "a\nb\n" && writes[0].after == "a\nc\n");
    CHECK(!writes[1].before && writes[1].after == "made");
    CHECK(dnd::endWriteCapture().empty());                // nothing open
    CHECK(dnd::writeFileAtomic(root + "/Other.md", "x")); // not captured
    // Undo: both put back; the new file goes.
    CHECK(dnd::restoreCapturedWrites(writes) == 2);
    CHECK(*dnd::readFile(root + "/Timeline.md") == "a\nb\n" && !fs::exists(root + "/New.md"));
    // A file changed since is left alone.
    dnd::beginWriteCapture();
    CHECK(dnd::writeFileAtomic(root + "/Timeline.md", "a\n"));
    const auto again = dnd::endWriteCapture();
    CHECK(dnd::writeFileAtomic(root + "/Timeline.md", "edited in Obsidian"));
    std::vector<std::string> skipped;
    CHECK(dnd::restoreCapturedWrites(again, &skipped) == 0 && skipped.size() == 1);
    CHECK(*dnd::readFile(root + "/Timeline.md") == "edited in Obsidian");
    fs::remove_all(root);
}
