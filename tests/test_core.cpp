#include "test_framework.h"

#include "core/config.h"
#include "core/rng.h"

#include <cstdio>
#include <fstream>

TEST(rng_same_seed_is_deterministic) {
    dnd::Rng a(42), b(42);
    for (int i = 0; i < 100; ++i) CHECK(a.uniform(1, 1000) == b.uniform(1, 1000));
}

TEST(rng_die_in_range) {
    dnd::Rng rng(7);
    for (int i = 0; i < 1000; ++i) {
        const int r = rng.die(20);
        CHECK(r >= 1 && r <= 20);
    }
}

TEST(config_round_trip) {
    const std::string path = "test_config.conf";
    {
        std::ofstream out(path);
        out << "# comment\n  spell_list = data/list.txt \n\nbroken line\nempty=\n";
    }
    dnd::Config cfg;
    CHECK(cfg.load(path));
    CHECK(cfg.get("spell_list") == "data/list.txt");
    CHECK(cfg.get("empty", "x").empty());
    CHECK(cfg.get("missing", "fallback") == "fallback");
    cfg.set("new_key", "42");
    CHECK(cfg.save(path));
    dnd::Config again;
    CHECK(again.load(path));
    CHECK(again.get("new_key") == "42");
    std::remove(path.c_str());
}

TEST(config_resolve_asset_path) {
    CHECK(dnd::resolveAssetPath("/abs/file.txt") == "/abs/file.txt");
    CHECK(dnd::resolveAssetPath("C:/x.txt") == "C:/x.txt");
    CHECK(dnd::resolveAssetPath("data/list.txt") == dnd::assetPath("data/list.txt"));
}
