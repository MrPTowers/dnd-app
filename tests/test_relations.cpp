#include "core/relations.h"
#include "test_framework.h"
#include <algorithm>
#include <chrono>
#include <set>

#include <cmath>

TEST(relations_parse) {
    const std::string note =
        "# Breanna\nKnows [[Abad]] from the guild.\n\n## Relationships\n- Rival: [[Medire Thorne]]\n"
        "- **Owes money to:** [[Taskmaster Ophelia]], [[Godfrey|the treasurer]]\n"
        "- Just text\n### Family\n- Sister: [[Amber]]\n## History\n- Enemy: [[Not Counted]]\n";
    const auto r = dnd::parseRelations(note);
    CHECK(r.size() == 4);
    CHECK(r[0].type == "Rival");
    CHECK(r[0].target == "Medire Thorne");
    CHECK(r[1].type == "Owes money to");
    CHECK(r[2].target == "Godfrey");
    CHECK(r[3].type == "Sister"); // sub-headings stay in the section
    CHECK(dnd::parseRelations("Rival: [[X]]").empty());
}

TEST(relations_layout) {
    // Two triangles joined by nothing: nodes in the same triangle end up closer than across.
    const std::vector<dnd::GraphEdge> edges = {{0, 1}, {1, 2}, {2, 0}, {3, 4}, {4, 5}, {5, 3}};
    const auto pos = dnd::layoutGraph(6, edges);
    CHECK(pos.size() == 6);
    auto dist = [&](int a, int b) {
        return std::hypot(pos[static_cast<std::size_t>(a)].first - pos[static_cast<std::size_t>(b)].first,
                          pos[static_cast<std::size_t>(a)].second - pos[static_cast<std::size_t>(b)].second);
    };
    CHECK(dist(0, 1) < dist(0, 4));
    CHECK(dist(3, 5) < dist(2, 3));
    for (const auto& [x, y] : pos) CHECK(x >= -0.01f && x <= 1.01f && y >= -0.01f && y <= 1.01f);
    CHECK(dnd::layoutGraph(0, {}).empty());
    CHECK(dnd::layoutGraph(1, {}).size() == 1);
}

TEST(relations_details_and_kinds) {
    const std::string note = "# Breanna\n\n## Relationships\n- Lover: [[Ophelia]] (secret)\n"
                             "- Owes money to: [[Taskmaster Ophelia]], [[Godfrey]] (one-way, weak)\n"
                             "- Former friend: [[Bram]] (Broken, strong, since the fire)\n- Rival: [[Medire]]\n";
    const auto r = dnd::parseRelations(note);
    CHECK(r.size() == 5);
    CHECK(r[0].secret && !r[0].broken && r[0].line == 3);
    CHECK(r[1].oneWay && r[1].strength == -1 && r[2].oneWay && r[2].target == "Godfrey" && r[2].line == 4);
    CHECK(r[3].broken && r[3].strength == 1 && r[3].extras.size() == 1 && r[3].extras[0] == "since the fire");
    CHECK(!r[4].secret && r[4].strength == 0);
    using K = dnd::RelationKind;
    CHECK(dnd::relationKind("Lover") == K::Romance && dnd::relationKind("Owes money to") == K::Work);
    CHECK(dnd::relationKind("Former friend") == K::Ally && dnd::relationKind("Rival") == K::Rival);
    CHECK(dnd::relationKind("Older sister") == K::Family && dnd::relationKind("Hates") == K::Rival);
    CHECK(dnd::relationKind("Serves") == K::Work && dnd::relationKind("Knows") == K::Other);
    CHECK(dnd::relationKind("Sonnet writer") == K::Other); // "son" only as a word
    CHECK(dnd::relationLine(r[3]) == "- Former friend: [[Bram]] (broken, strong, since the fire)");
    CHECK(dnd::relationLine(r[4]) == "- Rival: [[Medire]]");
}

TEST(relations_editing_the_section) {
    const std::string note = "# Breanna\n\n## Relationships\n- Rival: [[Medire]]\n"
                             "- Owes money to: [[Taskmaster Ophelia]], [[Godfrey]] (one-way)\n\n## History\nBorn.\n";
    dnd::Relation ally;
    ally.type = "Ally";
    ally.target = "Godfrey";
    ally.strength = 1;
    CHECK(dnd::addRelation(note, ally) == "# Breanna\n\n## Relationships\n- Rival: [[Medire]]\n"
                                          "- Owes money to: [[Taskmaster Ophelia]], [[Godfrey]] (one-way)\n"
                                          "- Ally: [[Godfrey]] (strong)\n\n## History\nBorn.\n");
    CHECK(dnd::addRelation("# Bram\nA smith.\n", ally) ==
          "# Bram\nA smith.\n\n## Relationships\n\n- Ally: [[Godfrey]] (strong)\n");
    // A line with two links loses only one.
    CHECK(dnd::removeRelation(note, 4, "Godfrey") ==
          "# Breanna\n\n## Relationships\n- Rival: [[Medire]]\n"
          "- Owes money to: [[Taskmaster Ophelia]] (one-way)\n\n## History\nBorn.\n");
    CHECK(dnd::removeRelation(note, 3, "Medire") ==
          "# Breanna\n\n## Relationships\n"
          "- Owes money to: [[Taskmaster Ophelia]], [[Godfrey]] (one-way)\n\n## History\nBorn.\n");
    dnd::Relation enemy;
    enemy.type = "Enemy";
    enemy.target = "Medire";
    enemy.secret = true;
    CHECK(dnd::replaceRelation(note, 3, "Medire", enemy) ==
          "# Breanna\n\n## Relationships\n- Enemy: [[Medire]] (secret)\n"
          "- Owes money to: [[Taskmaster Ophelia]], [[Godfrey]] (one-way)\n\n## History\nBorn.\n");
    CHECK(dnd::replaceRelation(note, 4, "Taskmaster Ophelia", ally) ==
          "# Breanna\n\n## Relationships\n- Rival: [[Medire]]\n- Owes money to: [[Godfrey]] (one-way)\n"
          "- Ally: [[Godfrey]] (strong)\n\n## History\nBorn.\n");
    const auto back = dnd::parseRelations(dnd::replaceRelation(note, 3, "Medire", enemy));
    CHECK(back[0].type == "Enemy" && back[0].secret);
}

#include "core/storage.h"
#include "core/timeline.h"
#include "core/vault.h"

#include <filesystem>

TEST(relations_continents_and_parties) {
    namespace fs = std::filesystem;
    const std::string root = "test_relations_continents";
    fs::remove_all(root);
    auto put = [&](const std::string& rel, const std::string& text) { dnd::writeFileAtomic(root + "/" + rel, text); };
    fs::create_directories(root + "/.obsidian");
    put("Places/Tegenmar/Tegenmar.md", "---\ntags:\n  - landmass\n---\n");
    put("Places/Vishnar/Vishnar.md", "---\ntags:\n  - landmass\n---\n");
    put("Places/Tegenmar/Resdayn/Annabar.md", "---\ntags:\n  - settlement\n---\n");
    put("Places/Tegenmar/Groups/Thieves Guild.md", "---\ntags:\n  - group\n---\n");
    put("NPCs/Tengenmar/Bram.md", "---\ntags:\n  - npc\nlocation: \"[[Annabar]]\"\n---\n");
    put("NPCs/Misc/Nobody.md", "---\ntags:\n  - npc\n---\n");
    put("PCs/Leif.md", "---\ntags:\n  - pc\n---\n");
    put("Parties/Wayseekers.md", "---\ntags:\n  - group\n  - party\n---\n## Members\n- [[Leif]]\n");
    put("Parties/Party 2.md", "---\ntags:\n  - Party\n---\n## Members\n- [[Bram]]\n"); // said outright: counts
    put("Parties/Tombseekers.md", "---\ntags:\n  - group\n---\n## Members\n- [[Bram]]\n## Allies\n- [[Leif]]\n");
    put("Places/Tegenmar/Groups/Circle.md", "---\ntags:\n  - group\n---\n## Members\n- [[Bram]]\n- [[Nobody]]\n"
                                            "- [[Leif]]\n");
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    const auto continents = dnd::landmassNames(vault);
    CHECK(continents.size() == 2 && continents[0] == "Tegenmar");
    auto note = [&](const std::string& path) { return vault.find(path); };
    CHECK(dnd::continentOf(vault, *note("Places/Tegenmar/Groups/Thieves Guild.md"), continents) == "Tegenmar");
    CHECK(dnd::continentOf(vault, *note("NPCs/Tengenmar/Bram.md"), continents) == "Tegenmar"); // via its location
    CHECK(dnd::continentOf(vault, *note("NPCs/Misc/Nobody.md"), continents).empty());
    CHECK(dnd::isPlayerParty(*note("Parties/Wayseekers.md")));
    CHECK(dnd::isPlayerParty(*note("Parties/Party 2.md")));
    CHECK(!dnd::isPlayerParty(*note("Parties/Tombseekers.md")));           // no #party tag
    CHECK(!dnd::isPlayerParty(*note("Places/Tegenmar/Groups/Circle.md"))); // a PC among its members isn't enough (#482)

    // #483: a party's continents, from its note and the timeline.
    put("Parties/Wayseekers.md", "---\ntags:\n  - party\ncontinents:\n  - \"[[Vishnar]]\"\n---\n");
    put("Parties/Party 2.md", "---\ntags:\n  - party\naliases:\n  - Party Two\n---\n");
    CHECK(vault.open(root));
    dnd::Calendar cal;
    cal.months.emplace_back();
    cal.months.back().name = "Arcanus";
    const auto timeline = dnd::parseTimeline("## Campaign\n- 14th of Arcanus year 357 PC\n\t- **Wayseekers**\n"
                                             "\t\t- Reach [[Annabar]]\n\t- Party Two\n\t\t- Sail on\n"
                                             "\t\t\t- Land at [[Annabar]]\n",
                                             cal);
    const auto way = dnd::partyContinents(vault, *note("Parties/Wayseekers.md"), continents, &timeline);
    CHECK(way.all == (std::vector<std::string>{"Vishnar", "Tegenmar"}) && way.latest == "Tegenmar");
    CHECK(dnd::partyContinents(vault, *note("Parties/Wayseekers.md"), continents, nullptr).latest == "Vishnar");
    const auto two = dnd::partyContinents(vault, *note("Parties/Party 2.md"), continents, &timeline); // by alias
    CHECK(two.all == std::vector<std::string>{"Tegenmar"} && two.latest == "Tegenmar");
    CHECK(dnd::partyContinents(vault, *note("Parties/Tombseekers.md"), continents, &timeline).all.empty());
    // Places named without links: whole words only, the longest name first, in the order written.
    put("Parties/Tombseekers.md", "---\ntags:\n  - party\n---\n");
    CHECK(vault.open(root));
    const auto plain = dnd::parseTimeline("- 2nd of Arcanus year 357 PC\n\t- **Tombseekers**\n\t\t- Leave Annabarton\n"
                                          "\t\t- Sail from annabar to the vishnar isles\n",
                                          cal);
    const auto tomb = dnd::partyContinents(vault, *note("Parties/Tombseekers.md"), continents, &plain);
    CHECK(tomb.all == (std::vector<std::string>{"Tegenmar", "Vishnar"}) && tomb.latest == "Vishnar");
    fs::remove_all(root);
}

TEST(relations_cluster_layout) {
    std::vector<dnd::ClusterBox> boxes;
    const auto pos = dnd::layoutClusters(5, {{0, 1}, {2, 3}, {1, 2}}, {0, 0, 1, 1, 2}, 3, &boxes);
    CHECK(pos.size() == 5 && boxes.size() == 3);
    for (std::size_t i = 0; i < pos.size(); ++i) {
        const int c = std::vector<int>{0, 0, 1, 1, 2}[i];
        const auto& b = boxes[static_cast<std::size_t>(c)];
        CHECK(pos[i].first >= b.x0 && pos[i].first <= b.x1 && pos[i].second >= b.y0 && pos[i].second <= b.y1);
    }
    CHECK(boxes[0].x1 <= boxes[1].x0 + 1e-4f || boxes[0].y1 <= boxes[1].y0 + 1e-4f); // not overlapping
    const auto wide = dnd::layoutClusters(5, {}, {0, 0, 1, 1, 2}, 3, &boxes, 2.0f);
    for (const auto& [x, y] : wide) CHECK(x >= 0 && x <= 2.0f && y >= 0 && y <= 1.0f);
}

TEST(relations_big_layout) { // #463: a few thousand nodes lay out quickly and spread out
    const int n = 3000;
    std::vector<dnd::GraphEdge> edges;
    for (int i = 1; i < n; ++i) edges.push_back({i, (i * 7) % i}); // a tree: each node tied to an earlier one
    const auto start = std::chrono::steady_clock::now();
    const auto pos = dnd::layoutGraph(n, edges);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(pos.size() == static_cast<std::size_t>(n));
    CHECK(seconds < 2.0); // every pair took minutes before
    // Spread over the square, not piled in one spot: most cells of a 10x10 grid have nodes.
    std::set<int> cells;
    for (const auto& [x, y] : pos) {
        CHECK(x >= -0.01f && x <= 1.01f && y >= -0.01f && y <= 1.01f);
        cells.insert(static_cast<int>(std::clamp(x, 0.0f, 0.999f) * 10) * 10 +
                     static_cast<int>(std::clamp(y, 0.0f, 0.999f) * 10));
    }
    CHECK(cells.size() > 40);
}
