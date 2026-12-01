#include "test_framework.h"

#include "core/dice_roller.h"

#include <cmath>
#include <cstdio>
#include <set>

namespace {
dnd::DiceExpression expr(const std::string& text) {
    std::string error;
    auto e = dnd::DiceExpression::parse(text, &error);
    if (!e) std::fprintf(stderr, "  parse failed for %s: %s\n", text.c_str(), error.c_str());
    return *e;
}
bool near(double a, double b, double eps = 1e-9) { return std::fabs(a - b) < eps; }
} // namespace

TEST(dice_roller_parses_plugin_syntax) {
    for (const char* ok :
         {"2d6+3",  "d20",     "d%",      "4dF",     "(1d8+2)*2", "10/2",     "4d6kh3",        "2d20kl1",
          "4d6dl1", "5d10dh2", "1d6!",    "1d10!>8", "1d6!!",     "2d6r1",    "1d20r<3",       "2d6ro1",
          "4d6u",   "6d6>4",   "5d10>=8", "3d6<3",   "4d6=6",     "-1d4 + 2", "2d6 + 1d4 - 1", "4d6k3"}) {
        std::string error;
        CHECK(dnd::DiceExpression::parse(ok, &error).has_value());
    }
    for (const char* bad : {"", "2d", "d", "3x", "1d6!>0", "1d6r<7", "(1d6", "2001d6", "1d0", "2d6>"}) {
        std::string error;
        CHECK(!dnd::DiceExpression::parse(bad, &error).has_value());
        CHECK(!error.empty());
    }
}

TEST(dice_roller_rolls_and_breakdown) {
    dnd::Rng rng(31);
    for (int i = 0; i < 300; ++i) {
        const auto r = expr("4d6kh3+2").roll(rng);
        CHECK(r.total >= 5 && r.total <= 20);
        CHECK(r.terms.size() == 1 && r.terms[0].dice.size() == 4);
        int kept = 0;
        for (const auto& d : r.terms[0].dice) kept += d.kept ? 1 : 0;
        CHECK(kept == 3);
        CHECK(r.breakdown.rfind("4d6kh3 [", 0) == 0 && r.breakdown.find(" + 2 = ") != std::string::npos);
    }
    // Disadvantage keeps the lower die.
    for (int i = 0; i < 100; ++i) {
        const auto r = expr("2d20kl1").roll(rng);
        const auto& d = r.terms[0].dice;
        CHECK(r.total == std::min(d[0].value, d[1].value));
    }
    // Fudge dice and percentile.
    for (int i = 0; i < 200; ++i) {
        const int f = expr("4dF").roll(rng).total;
        CHECK(f >= -4 && f <= 4);
        const int p = expr("d%").roll(rng).total;
        CHECK(p >= 1 && p <= 100);
    }
    // Arithmetic and precedence.
    CHECK(expr("2+3*4").roll(rng).total == 14);
    CHECK(expr("(2+3)*4").roll(rng).total == 20);
    CHECK(expr("7/2").roll(rng).total == 3);
    CHECK(expr("-3+1").roll(rng).total == -2);
}

TEST(dice_roller_explode_reroll_unique_success) {
    dnd::Rng rng(32);
    bool sawExplosion = false;
    for (int i = 0; i < 500; ++i) {
        const auto r = expr("1d6!").roll(rng);
        const auto& dice = r.terms[0].dice;
        for (std::size_t k = 0; k + 1 < dice.size(); ++k) CHECK(dice[k].value == 6 && dice[k].exploded);
        if (dice.size() > 1) sawExplosion = true;
        const auto c = expr("1d6!!").roll(rng); // compound: one die
        CHECK(c.terms[0].dice.size() == 1);
        const auto rr = expr("2d6r1").roll(rng);
        for (const auto& d : rr.terms[0].dice)
            if (!d.discarded) CHECK(d.value != 1);
        const auto ro = expr("1d20ro<20").roll(rng); // reroll once: at most one discarded die
        int discarded = 0;
        for (const auto& d : ro.terms[0].dice) discarded += d.discarded ? 1 : 0;
        CHECK(discarded <= 1);
        const auto u = expr("4d6u").roll(rng);
        std::set<int> seen;
        for (const auto& d : u.terms[0].dice)
            if (!d.discarded) CHECK(seen.insert(d.value).second);
        const auto s = expr("6d6>4").roll(rng);
        int successes = 0;
        for (const auto& d : s.terms[0].dice) successes += d.value > 4 ? 1 : 0;
        CHECK(s.total == successes && s.terms[0].countsSuccesses);
    }
    CHECK(sawExplosion);
}

TEST(dice_roller_crits_and_advantage) {
    dnd::Rng rng(33);
    bool crit = false, fumble = false;
    for (int i = 0; i < 2000 && !(crit && fumble); ++i) {
        const auto r = expr("1d20+5").roll(rng);
        crit |= r.critical;
        fumble |= r.fumble;
        CHECK(r.critical == (r.total == 25));
    }
    CHECK(crit && fumble);
    CHECK(dnd::applyAdvantage("1d20+5", 1) == "2d20kh1+5");
    CHECK(dnd::applyAdvantage("d20 + 3", -1) == "2d20kl1 + 3");
    CHECK(dnd::applyAdvantage("2d6+3", 1) == "2d6+3");     // no d20
    CHECK(dnd::applyAdvantage("2d20kh1", 1) == "2d20kh1"); // already rolling two
    CHECK(dnd::applyAdvantage("1d20", 0) == "1d20");
}

TEST(dice_roller_exact_distributions) {
    const auto d6 = expr("2d6").distribution();
    CHECK(d6.exact && d6.min == 2 && d6.max == 12 && near(d6.mean, 7.0));
    CHECK(near(d6.probabilities.at(7), 6.0 / 36.0));
    const auto adv = expr("2d20kh1").distribution();
    CHECK(adv.exact && near(adv.mean, 13.825) && near(adv.probabilities.at(20), 39.0 / 400.0));
    const auto stats = expr("4d6kh3").distribution();
    CHECK(stats.exact && near(stats.mean, 12.2446, 1e-4));
    const auto pool = expr("6d6>4").distribution(); // binomial(6, 1/3)
    CHECK(pool.exact && near(pool.mean, 2.0, 1e-9));
    const auto withMod = expr("1d8+2*3").distribution();
    CHECK(withMod.min == 7 && withMod.max == 14);
    const auto boom = expr("1d6!").distribution(50000); // simulated, mean 4.2
    CHECK(!boom.exact && std::fabs(boom.mean - 4.2) < 0.1);
}

TEST(dice_roller_table_rolls) {
    dnd::Rng rng(34);
    const std::string note =
        "# Encounters\n\n## Forest\n\n| d6 | Encounter |\n|---|---|\n| 1-2 | Wolves |\n| 3–5 | Bandits |\n"
        "| 6 | An owlbear |\n\n## City\n\n- Pickpocket\n- Town guard\n- Street preacher\n";
    for (int i = 0; i < 100; ++i) {
        const auto forest = dnd::rollOnTable(note, "Forest", rng);
        CHECK(forest.has_value() && forest->die == "d6" && forest->options == 3);
        if (!forest) continue;
        const std::string expected = forest->roll <= 2 ? "Wolves" : forest->roll <= 5 ? "Bandits" : "An owlbear";
        CHECK(forest->result == expected);
        const auto city = dnd::rollOnTable(note, "city", rng);
        CHECK(city && city->options == 3 && city->die == "row");
    }
    const auto plain = dnd::rollOnTable("| Name | Note |\n|---|---|\n| Ash | grey |\n| Bram | tall |\n", "", rng);
    CHECK(plain && (plain->result == "Ash | grey" || plain->result == "Bram | tall"));
    CHECK(!dnd::rollOnTable("Just text.", "", rng).has_value());
    CHECK(!dnd::rollOnTable(note, "Desert", rng).has_value());
}
