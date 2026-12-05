#include "test_framework.h"

#include "core/data_update.h"

TEST(data_update_listing_and_plan) {
    const std::string listing = R"json([
        {"name": "bestiary-mm.json", "type": "file", "sha": "a1"},
        {"name": "fluff-bestiary-mm.json", "type": "file", "sha": "x"},
        {"name": "index.json", "type": "file", "sha": "i1"},
        {"name": "img", "type": "dir", "sha": "d"}
    ])json";
    const auto files = dnd::parseDataListing(listing, "bestiary");
    CHECK(files.size() == 2 && files[0].path == "bestiary/bestiary-mm.json" && files[1].path == "bestiary/index.json");
    CHECK(dnd::parseDataListing(R"json({"message": "API rate limit exceeded"})json", "").empty());
    CHECK(dnd::isWantedDataFile("loot.json") && !dnd::isWantedDataFile("fluff-books.json"));
    CHECK(dnd::isWantedDataFile("generated/gendata-tables.json") && !dnd::isWantedDataFile("generated/README.md"));
    CHECK(dnd::isWantedDataFile("optionalfeatures.json")); // infusions, invocations, fighting styles

    dnd::DataManifest m;
    m.files = {{"bestiary/bestiary-mm.json", "old"}, {"bestiary/index.json", "i1"}, {"bestiary/gone.json", "g"}};
    const auto plan = dnd::planDataUpdate(files, m, [](const std::string&) { return true; });
    CHECK(plan.download.size() == 1 && plan.download[0].path == "bestiary/bestiary-mm.json");
    CHECK(plan.remove == std::vector<std::string>({"bestiary/gone.json"}));
    // A file deleted from disk is fetched again.
    const auto missing = dnd::planDataUpdate(files, m, [](const std::string& p) { return p != "bestiary/index.json"; });
    CHECK(missing.download.size() == 2);

    m.checked = 1000;
    const auto round = dnd::parseDataManifest(dnd::dataManifestJson(m));
    CHECK(round.checked == 1000 && round.files == m.files);
    CHECK(dnd::dataUpdateDue(m, 1000 + 7 * 24 * 3600) && !dnd::dataUpdateDue(m, 2000));
    CHECK(dnd::describeDataChanges({"bestiary/a.json", "bestiary/b.json", "spells/spells-phb.json"}) ==
          "3 files: monsters, spells");
}
