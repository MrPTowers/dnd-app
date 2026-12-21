#include "core/player_view.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>

namespace dnd {

int healthLevel(int hp, int maxHp) {
    if (hp <= 0) return 4;
    if (maxHp <= 0 || hp >= maxHp) return 0;
    if (hp * 4 <= maxHp) return 3;
    if (hp * 2 <= maxHp) return 2;
    return 1;
}

std::string healthDescriptor(int hp, int maxHp) {
    static const char* names[] = {"Healthy", "Wounded", "Bloodied", "Near death", "Down"};
    return names[healthLevel(hp, maxHp)];
}

std::string playerFacingName(const Combatant& c) { return c.playerName.empty() ? c.name : c.playerName; }

PlayerView buildPlayerView(const Encounter& encounter) {
    PlayerView view;
    view.combat = encounter.started();
    view.round = encounter.round();
    const auto& all = encounter.combatants();
    view.entries.reserve(all.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Combatant& c = all[i];
        if (!c.isPlayer && c.companionOf.empty() && c.visibility == 2) continue; // hidden from the players
        PlayerViewEntry e;
        e.id = c.id;
        e.name = playerFacingName(c);
        e.current = view.combat && static_cast<int>(i) == encounter.activeIndex();
        e.player = c.isPlayer || !c.companionOf.empty(); // the party's side: companions aren't targets
        e.lair = c.isLair;
        if (!c.isLair && (c.isPlayer || !c.companionOf.empty() || c.visibility == 0)) {
            e.healthLevel = healthLevel(c.hp, c.maxHp);
            e.health = healthDescriptor(c.hp, c.maxHp);
            e.down = c.hp <= 0;
            if (c.isPlayer && e.down) {
                e.deathSuccesses = c.deathSuccesses;
                e.deathFailures = c.deathFailures;
            }
            for (std::size_t k = 0; k < kConditionNames.size(); ++k)
                if (c.hasCondition(k)) e.conditions.emplace_back(kConditionNames[k]);
        }
        if (e.current) view.current = e.name;
        view.entries.push_back(std::move(e));
    }
    // Up next: the next combatant after the current one that still takes turns.
    if (view.combat && !all.empty()) {
        const int n = static_cast<int>(all.size());
        for (int step = 1; step < n; ++step) {
            const Combatant& c = all[static_cast<std::size_t>((encounter.activeIndex() + step) % n)];
            if (!c.isDefeated() && (c.isPlayer || c.visibility != 2)) {
                view.upNext = playerFacingName(c);
                break;
            }
        }
    }
    return view;
}

namespace {
PlayerMapToken toPlayerToken(const MapToken& t, const Combatant& k, const Encounter& encounter) {
    const bool party = k.isPlayer || !k.companionOf.empty();
    PlayerMapToken p;
    p.name = playerFacingName(k);
    p.col = t.col;
    p.row = t.row;
    p.player = party;
    p.current = encounter.started() && &k - encounter.combatants().data() == encounter.activeIndex();
    p.down = k.hp <= 0;
    if (party || k.visibility == 0) {
        p.health = healthDescriptor(k.hp, k.maxHp);
        p.healthLevel = healthLevel(k.hp, k.maxHp);
    }
    return p;
}

const Combatant* combatantFor(const Encounter& encounter, const MapToken& t) {
    const auto& all = encounter.combatants();
    const auto it =
        std::find_if(all.begin(), all.end(), [&](const Combatant& k) { return k.name == t.name && !k.isLair; });
    return it == all.end() ? nullptr : &*it;
}

nlohmann::json tokenJson(const PlayerMapToken& t) {
    nlohmann::json j{{"name", t.name},       {"col", t.col},   {"row", t.row},       {"player", t.player},
                     {"current", t.current}, {"down", t.down}, {"health", t.health}, {"level", t.healthLevel}};
    if (t.free) {
        j["color"] = t.color;
        j["size"] = t.size;
    }
    return j;
}

PlayerMapToken freePlayerToken(const MapToken& t) {
    PlayerMapToken p;
    p.name = t.name;
    p.col = t.col;
    p.row = t.row;
    p.free = true;
    p.color = t.free->color;
    p.picture = t.free->picture;
    p.size = t.free->size;
    return p;
}

// Whether players see any square of a free token (#515).
bool freeSeen(const MapToken& t, const std::function<bool(int, int)>& seen) {
    for (int dc = 0; dc < t.free->size; ++dc)
        for (int dr = 0; dr < t.free->size; ++dr)
            if (seen(t.col + dc, t.row + dr)) return true;
    return false;
}

// Whether a line (a wall or a door) touches a cell players know: one of the cells around its middle.
bool nearKnown(const std::set<std::pair<int, int>>& known, double x1, double y1, double x2, double y2) {
    const double mx = (x1 + x2) / 2, my = (y1 + y2) / 2;
    for (const double dx : {-0.25, 0.25})
        for (const double dy : {-0.25, 0.25})
            if (known.count({static_cast<int>(std::floor(mx + dx)), static_cast<int>(std::floor(my + dy))}))
                return true;
    return false;
}
} // namespace

bool PlayerBattleMap::seenAt(int col, int row) const {
    if (!sight) return true;
    if (cols <= 0 || col < c0 || row < r0 || col >= c0 + cols) return false;
    const std::size_t i =
        static_cast<std::size_t>(row - r0) * static_cast<std::size_t>(cols) + static_cast<std::size_t>(col - c0);
    return i < seen.size() && seen[i] != '0';
}

PlayerBattleMap buildPlayerBattleMap(const BattleMap& map, const Encounter& encounter, int width, int height,
                                     const SightGrid* partySight) {
    PlayerBattleMap out;
    out.name = map.name;
    out.imagePath = map.image;
    out.width = std::max(0, width);
    out.height = std::max(0, height);
    out.cell = map.cell;
    out.offsetX = map.offsetX;
    out.offsetY = map.offsetY;
    out.fog = map.fog;
    const auto [c0, r0] = map.cellAt(0, 0);
    const auto [c1, r1] = map.cellAt(std::max(0, width - 1), std::max(0, height - 1));
    const bool sight = map.sight && partySight;
    if (sight) {
        out.sight = true;
        out.fog = true;
        out.c0 = partySight->c0;
        out.r0 = partySight->r0;
        out.cols = partySight->cols;
        out.seen = seenDigits(*partySight);
    }
    std::set<std::pair<int, int>> known;
    for (int col = c0; col <= c1; ++col)
        for (int row = r0; row <= r1; ++row)
            if (sight ? map.known(col, row) || partySight->seenAt(col, row) != kUnseen
                      : map.fog && map.visible(col, row))
                known.insert({col, row});
    if (out.fog) out.revealed.assign(known.begin(), known.end());
    // Doors (never secret ones) always, open or shut (a generated map's picture leaves doorways empty, #505): the
    // ones by known cells when there's fog or sight.
    for (const auto& d : map.doors)
        if (!d.secret && (!out.fog || nearKnown(known, d.x1, d.y1, d.x2, d.y2))) out.doors.push_back(d);
    if (sight)
        for (const auto& w : map.walls)
            if (nearKnown(known, w.x1, w.y1, w.x2, w.y2)) out.walls.push_back(w);
    for (const auto& t : map.tokens) {
        if (t.free) { // a free token (#515): never when hidden; like a monster, only where players see
            if (!t.free->hidden && freeSeen(t, [&](int col, int row) {
                    return sight ? partySight->seenAt(col, row) != kUnseen : map.visible(col, row);
                }))
                out.tokens.push_back(freePlayerToken(t));
            continue;
        }
        const Combatant* k = combatantFor(encounter, t);
        if (!k) continue;
        const bool party = k->isPlayer || !k->companionOf.empty();
        if (!party && k->visibility == 2) continue;
        if (!party && (sight ? partySight->seenAt(t.col, t.row) == kUnseen : !map.visible(t.col, t.row))) continue;
        out.tokens.push_back(toPlayerToken(t, *k, encounter));
    }
    return out;
}

std::string playerMapSightJson(const BattleMap& map, const Encounter& encounter, const SightGrid& own) {
    nlohmann::json tokens = nlohmann::json::array();
    for (const auto& t : map.tokens) {
        if (t.free) {
            if (!t.free->hidden && freeSeen(t, [&](int col, int row) { return own.seenAt(col, row) != kUnseen; }))
                tokens.push_back(tokenJson(freePlayerToken(t)));
            continue;
        }
        const Combatant* k = combatantFor(encounter, t);
        if (!k || k->isPlayer || !k->companionOf.empty() || k->visibility == 2 || own.seenAt(t.col, t.row) == kUnseen)
            continue;
        tokens.push_back(tokenJson(toPlayerToken(t, *k, encounter)));
    }
    return nlohmann::json{{"map", map.name},         {"c0", own.c0},    {"r0", own.r0}, {"cols", own.cols},
                          {"seen", seenDigits(own)}, {"tokens", tokens}}
        .dump();
}

std::string playerViewJson(const PlayerView& view, const std::string& handoutUrl, const std::string& battleMapUrl) {
    nlohmann::json j;
    j["combat"] = view.combat;
    j["round"] = view.round;
    j["current"] = view.current;
    j["upNext"] = view.upNext;
    if (view.handoutTitle.empty())
        j["handout"] = nullptr;
    else if (!view.handoutText.empty())
        j["handout"] = {{"title", view.handoutTitle}, {"url", ""}, {"text", view.handoutText}};
    else
        j["handout"] = {{"title", view.handoutTitle}, {"url", handoutUrl}};
    if (view.journeyShown) {
        nlohmann::json path = nlohmann::json::array();
        for (const auto& [x, y] : view.journey.path) path.push_back({x, y});
        j["journey"] = {{"title", view.journey.title},
                        {"url", handoutUrl},
                        {"path", path},
                        {"party", {view.journey.partyX, view.journey.partyY}}};
    } else {
        j["journey"] = nullptr;
    }
    if (view.battleMapShown && view.handoutTitle.empty() && !view.journeyShown) {
        const PlayerBattleMap& m = view.battleMap;
        nlohmann::json revealed = nlohmann::json::array(), tokens = nlohmann::json::array();
        for (const auto& [c, r] : m.revealed) revealed.push_back({c, r});
        // With line of sight each player's page gets the others they see with their sheet (playerMapSightJson):
        // the shared state has only the party's tokens.
        for (const auto& t : m.tokens)
            if (!m.sight || t.player) tokens.push_back(tokenJson(t));
        j["battleMap"] = {{"name", m.name},       {"url", battleMapUrl},  {"width", m.width},     {"height", m.height},
                          {"cell", m.cell},       {"offsetX", m.offsetX}, {"offsetY", m.offsetY}, {"fog", m.fog},
                          {"revealed", revealed}, {"tokens", tokens}};
        nlohmann::json doors = nlohmann::json::array(), walls = nlohmann::json::array();
        for (const auto& d : m.doors) doors.push_back({d.x1, d.y1, d.x2, d.y2, d.open});
        j["battleMap"]["doors"] = doors;
        if (m.sight) {
            // The walls only on a plain board (over the internet): the picture shows them.
            if (battleMapUrl.empty())
                for (const auto& w : m.walls) walls.push_back({w.x1, w.y1, w.x2, w.y2});
            j["battleMap"]["sight"] = {{"c0", m.c0}, {"r0", m.r0}, {"cols", m.cols}, {"seen", m.seen}};
            j["battleMap"]["walls"] = walls;
        }
    } else {
        j["battleMap"] = nullptr;
    }
    j["entries"] = nlohmann::json::array();
    for (const auto& e : view.entries)
        j["entries"].push_back({{"id", e.id},
                                {"name", e.name},
                                {"current", e.current},
                                {"player", e.player},
                                {"lair", e.lair},
                                {"down", e.down},
                                {"health", e.health},
                                {"level", e.healthLevel},
                                {"conditions", e.conditions},
                                {"deathSaves", {e.deathSuccesses, e.deathFailures}}});
    return j.dump();
}

} // namespace dnd
