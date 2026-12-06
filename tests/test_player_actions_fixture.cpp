// The player actions in tests/fixtures/player_actions.json, run through the app's applyPlayerAction. The Cloudflare
// Worker's applyAction runs the same cases (tests/cloud/worker_test.mjs), so the two rule sets stay the same (#324).

#include "test_framework.h"

#include "core/character.h"
#include "core/player_sheet.h"
#include "core/storage.h"

#include <nlohmann/json.hpp>

#include <string>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace {

using json = nlohmann::json;

// "items.1.quantity" in a page-shaped character (nullptr when it isn't there).
const json* at(const json& j, const std::string& path) {
    const json* v = &j;
    std::size_t start = 0;
    while (v && start <= path.size()) {
        const std::size_t dot = path.find('.', start);
        const std::string key = path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (v->is_array()) {
            const std::size_t i = static_cast<std::size_t>(std::stoul(key));
            v = i < v->size() ? &(*v)[i] : nullptr;
        } else if (v->is_object() && v->contains(key)) {
            v = &(*v)[key];
        } else {
            v = nullptr;
        }
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return v;
}

json page(const dnd::Character& c) { return json::parse(dnd::playerSheetJson(c, {}, {}))["character"]; }

} // namespace

TEST(player_actions_fixture) {
    const auto text = dnd::readFile(DND_TEST_FIXTURES "/player_actions.json");
    CHECK(text.has_value());
    if (!text) return;
    const json fixture = json::parse(*text);
    const auto base = dnd::characterFromJson(fixture["file"].dump());
    CHECK(base.has_value());
    if (!base) return;
    // The saved character and the page-shaped one the worker starts from are the same character.
    if (page(*base) != fixture["page"]) {
        std::fprintf(stderr, "  player_actions.json: 'page' isn't the page form of 'file'. The page form now:\n%s\n",
                     page(*base).dump().c_str());
        CHECK(false);
    }
    int cases = 0;
    for (const auto& kase : fixture["cases"]) {
        const std::string name = kase["name"].get<std::string>();
        dnd::Character c = *base;
        bool lastValid = false;
        for (const auto& step : kase["steps"]) lastValid = dnd::applyPlayerAction(c, step.dump()).valid;
        const json& expect = kase["expect"];
        bool ok = expect.is_null() ? !lastValid : lastValid;
        const json after = page(c);
        if (ok && expect.is_object())
            for (const auto& [path, value] : expect.items()) {
                const json* got = at(after, path);
                if (!got || *got != value) {
                    std::fprintf(stderr, "  %s: %s is %s, expected %s\n", name.c_str(), path.c_str(),
                                 got ? got->dump().c_str() : "missing", value.dump().c_str());
                    ok = false;
                }
            }
        if (!ok) std::fprintf(stderr, "  case failed: %s\n", name.c_str());
        CHECK(ok);
        ++cases;
    }
    CHECK(cases >= 30);
}
