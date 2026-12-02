#include "test_framework.h"

#include "core/talespire_follow.h"

namespace {
dnd::Combatant named(const std::string& name, int id) {
    dnd::Combatant c;
    c.name = name;
    c.id = id;
    return c;
}
} // namespace

TEST(talespire_names) {
    CHECK(dnd::cleanCreatureName(" <color=#ff0000>Goblin</color> 2 ") == "Goblin 2");
    CHECK(dnd::cleanCreatureName("Ogre") == "Ogre");
    CHECK(dnd::baseCreatureName("Goblin 2") == "Goblin");
    CHECK(dnd::baseCreatureName("Goblin #12") == "Goblin");
    CHECK(dnd::baseCreatureName("Goblin (3)") == "Goblin");
    CHECK(dnd::baseCreatureName("Hobgoblin Captain") == "Hobgoblin Captain");
    CHECK(dnd::baseCreatureName("R2D2") == "R2D2");
    CHECK(dnd::baseCreatureName("42") == "42");
}

TEST(talespire_follow_order) {
    std::vector<dnd::Combatant> cs = {named("Elara", 1), named("Goblin 1", 2), named("Lair actions", 3),
                                      named("Ogre", 4)};
    cs[2].isLair = true;
    cs[3].taleSpireId = "t-ogre";
    const std::vector<dnd::TaleSpireTurn> queue = {
        {"t-ogre", "Big Ogre", false}, {"t-gob", "goblin 1", false}, {"t-new", "Wolf", false}, {"t-el", "Elara", true}};
    auto r = dnd::followTaleSpire(cs, queue, 3);
    // Ogre by id (despite the rename), Goblin and Elara by name; the wolf is new.
    CHECK(r.missing.size() == 1 && r.missing[0] == 2);
    CHECK(cs.size() == 4 && cs[0].id == 4 && cs[1].id == 2 && cs[2].id == 1 && cs[3].id == 3);
    CHECK(cs[1].taleSpireId == "t-gob" && cs[2].taleSpireId == "t-el" && cs[3].taleSpireId.empty());
    CHECK(r.activeIndex == 2); // Elara (queue item 3; the wolf isn't in the encounter yet)
    // The active item is missing: no active combatant.
    r = dnd::followTaleSpire(cs, queue, 2);
    CHECK(r.activeIndex == -1 && r.missing.size() == 1);
    // A second follow keeps everything linked by id.
    std::vector<dnd::TaleSpireTurn> reordered = {{"t-el", "Elara", true}, {"t-ogre", "Big Ogre", false}};
    r = dnd::followTaleSpire(cs, reordered, 0);
    CHECK(r.missing.empty() && r.activeIndex == 0 && cs[0].id == 1 && cs[1].id == 4 && cs[2].id == 2);
}
