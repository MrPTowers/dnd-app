#include "core/relations.h"
#include "test_framework.h"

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
