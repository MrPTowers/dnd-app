#include "core/whispers.h"
#include "test_framework.h"

#include <nlohmann/json.hpp>

TEST(whispers_threads_and_unread) {
    dnd::Whispers w;
    CHECK(dnd::addWhisper(w, "Leif", false, "  Can I sneak away?  ", 1000));
    CHECK(!dnd::addWhisper(w, "Leif", false, "   ", 1000));
    CHECK(dnd::addWhisper(w, "Tenzin", false, "Hi", 2000));
    CHECK(dnd::addWhisper(w, "Leif", true, "Roll Stealth", 3000));
    CHECK(w.list[0].text == "Can I sneak away?");
    CHECK(dnd::unreadWhispers(w, "", true) == 2 && dnd::unreadWhispers(w, "Leif", true) == 1);
    CHECK(dnd::unreadWhispers(w, "Leif", false) == 1);
    CHECK(dnd::markWhispersRead(w, "Leif", true) && !dnd::markWhispersRead(w, "Leif", true));
    CHECK(dnd::unreadWhispers(w, "", true) == 1);
    CHECK(dnd::whispersFromJson(dnd::whispersToJson(w)) == w);
    const auto thread = nlohmann::json::parse(dnd::whisperThreadJson(w, "Leif"));
    CHECK(thread.size() == 2 && thread[1]["fromDm"] == true && thread[1]["text"] == "Roll Stealth");
}

TEST(whisper_actions_from_a_player) {
    dnd::Whispers w;
    CHECK(dnd::isWhisperAction(R"({"op":"whisper","text":"x"})") && dnd::isWhisperAction(R"({"op":"whisperRead"})"));
    CHECK(!dnd::isWhisperAction(R"({"op":"damage","amount":1})"));
    std::string why;
    CHECK(!dnd::applyWhisperAction(w, "Leif", R"({"op":"whisper","text":""})", 1, &why) && !why.empty());
    CHECK(dnd::applyWhisperAction(w, "Leif", "{\"op\":\"whisper\",\"text\":\"a\\nb %% c\"}", 1));
    CHECK(w.list[0].text == "a b % c" && !w.list[0].fromDm);
    dnd::addWhisper(w, "Leif", true, "ok", 2);
    CHECK(dnd::applyWhisperAction(w, "Leif", R"({"op":"whisperRead"})", 3) && w.list[1].read);
    std::string longText(900, 'x');
    dnd::addWhisper(w, "Leif", false, longText, 4);
    CHECK(w.list.back().text.size() == dnd::kWhisperMaxText);
}

TEST(whispers_in_the_session_note) {
    dnd::Whisper a{"Leif", false, "Can I sneak away?", 75600000LL, false, false}; // 21:00 UTC
    CHECK(dnd::whisperNoteLine(a, 0) == "%% 21:00 Leif to the DM: Can I sneak away? %%");
    a.fromDm = true;
    CHECK(dnd::whisperNoteLine(a, -240) == "%% 17:00 DM to Leif: Can I sneak away? %%");
    const std::string note = "# Session 3\n\nNotes.\n";
    const std::string once = dnd::addWhisperLines(note, {"%% a %%"});
    CHECK(once == "# Session 3\n\nNotes.\n\n## DnD Toolbox\n\n### Whispers\n\n%% a %%\n");
    const std::string twice = dnd::addWhisperLines(once + "\n### Loot\n\n- gold\n", {"%% b %%"});
    CHECK(twice ==
          "# Session 3\n\nNotes.\n\n## DnD Toolbox\n\n### Whispers\n\n%% a %%\n%% b %%\n\n### Loot\n\n- gold\n");
}
