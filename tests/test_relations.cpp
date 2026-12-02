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
