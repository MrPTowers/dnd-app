#include "core/map_key.h"

#include "core/map_furniture.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace dnd {

namespace {

// The same numbers from the same seed everywhere.
struct KeyRng {
    std::uint64_t state;
    explicit KeyRng(std::uint32_t seed)
        : state(0xD1B54A32D192ED03ull ^ (static_cast<std::uint64_t>(seed) << 21) ^ seed) {}
    std::uint32_t next() {
        state += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return static_cast<std::uint32_t>((z ^ (z >> 31)) >> 32);
    }
    int range(int lo, int hi) {
        return hi <= lo ? lo : lo + static_cast<int>(next() % static_cast<std::uint32_t>(hi - lo + 1));
    }
    double unit() { return next() / 4294967296.0; }
    template <typename T>
    const T& pick(const std::vector<T>& v) {
        return v[static_cast<std::size_t>(range(0, static_cast<int>(v.size()) - 1))];
    }
};

std::vector<std::string> features(const GeneratedMap& m) {
    switch (m.options.type) {
    case MapType::Cave:
        return {"Water drips from the ceiling into a cold pool.", "Glowing fungus lights the walls a faint green.",
                "Bones are piled in a corner, gnawed clean.", "A narrow crack in the wall breathes cold air.",
                "Bats roost overhead and scatter at light."};
    case MapType::Tavern:
        return {"A fire crackles; the smell of stew hangs in the air.", "A card game has been left mid-hand.",
                "Muddy boot prints lead to the back.", "A notice board is crowded with bounties.",
                "Empty tankards and a spilled drink on the floor."};
    case MapType::Forest:
        return {"An old standing stone, its carvings worn smooth.", "A deer carcass, freshly killed.",
                "Mushrooms grow in a perfect ring.", "A hunter's snare hangs from a branch.",
                "Birdsong stops all at once."};
    case MapType::Temple:
        return {"Faded murals show a forgotten god's deeds.", "Candles still burn before a cracked idol.",
                "Prayer cushions lie scattered and torn.", "An offering bowl holds a few old coins.",
                "Whispered chanting seems to come from the walls."};
    case MapType::Castle:
        return {"Banners of a fallen house hang in tatters.", "Weapon racks stand half empty.",
                "A long table is set for a feast no one ate.", "Arrow slits let in thin bars of light.",
                "A suit of armor stands watch by the door."};
    case MapType::Sewer:
        return {"Foul water rushes through a broken grate.", "A rusted ladder climbs to a sealed hatch.",
                "Rats swarm and vanish into the walls.", "A lantern hangs from a hook, still warm.",
                "Graffiti marks a smugglers' route."};
    case MapType::Ship:
        return {"Ropes and sailcloth are coiled neatly.", "A sea chest sits half open.",
                "Charts are pinned to the wall, one route circled.", "The smell of tar and salt.",
                "A hammock sways with the boat."};
    default:
        return {"Old bloodstains mark the flagstones.",         "A collapsed shelf spills rotten scrolls.",
                "Chains hang from the wall, one still locked.", "Strange runes are scratched into the floor.",
                "A cold draft makes the torches gutter.",       "Rubble half blocks a side passage."};
    }
}

const std::vector<std::string> kTraps = {
    "A pressure plate fires darts", "A tripwire drops a net and rings a bell", "A hidden pit opens under the floor",
    "Poison needles guard a lock",  "A swinging blade drops from the ceiling", "Runes on the floor burst into flame"};
const std::vector<std::string> kItems = {"a potion of healing", "a scroll of a 1st-level spell",
                                         "a silver dagger",     "a bag of gemstones",
                                         "a +1 weapon",         "a wand with a few charges"};

std::string tierDice(int level) { return level <= 4 ? "2d10" : level <= 10 ? "4d10" : level <= 16 ? "10d10" : "18d10"; }

} // namespace

std::vector<std::string> mapEnvironments(const GeneratedMap& m) {
    switch (m.options.type) {
    case MapType::Dungeon: return {"underdark", "urban", "mountain"};
    case MapType::Cave: return {"underdark", "mountain", "hill"};
    case MapType::Tavern: return {"urban", "grassland"};
    case MapType::Forest: return {"forest", "grassland"};
    case MapType::Temple: return {"urban", "underdark", "planar"};
    case MapType::Castle: return {"urban", "hill", "mountain", "grassland"};
    case MapType::Sewer:
        return m.variant == "mine" ? std::vector<std::string>{"underdark", "mountain"}
                                   : std::vector<std::string>{"urban", "underdark", "swamp"};
    case MapType::Ship:
        return m.variant == "camp" ? std::vector<std::string>{"grassland", "forest", "hill"}
                                   : std::vector<std::string>{"coastal", "underwater"};
    }
    return {};
}

int keyXpPerCharacter(int level) {
    static const int kXp[] = {50,   100,  150,  250,  500,  600,  750,  900,  1100, 1200,
                              1600, 2000, 2200, 2500, 2800, 3200, 3900, 4200, 4900, 5700};
    return kXp[std::clamp(level, 1, 20) - 1];
}

namespace {

// "a throne", "three bunks", "sacks": a piece of furniture for a key line (#518).
std::string pieceWords(const std::string& kind, int count) {
    static const std::map<std::string, std::string> kOld = {
        {"altar", "Altar"}, {"statue", "Statue"}, {"sarcophagus", "Sarcophagus"},
        {"bar", "Bar"},     {"hearth", "Hearth"}, {"well", "Well"}};
    std::string name;
    if (const FurnitureKind* k = furnitureKind(kind))
        name = k->name;
    else if (const auto it = kOld.find(kind); it != kOld.end())
        name = it->second;
    else
        return "";
    for (auto& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool mass = name.back() == 's' || name == "hay" || name == "cargo";
    if (mass) return name;
    if (count == 1) return (std::string("aeiou").find(name[0]) != std::string::npos ? "an " : "a ") + name;
    static const char* const kNumbers[] = {"", "one", "two", "three", "four", "five", "six", "seven", "eight"};
    std::string plural = name, tail;
    if (const auto of = plural.find(" of "); of != std::string::npos) { // "piles of books"
        tail = plural.substr(of);
        plural = plural.substr(0, of);
    }
    const bool es = plural.size() > 2 && (plural.compare(plural.size() - 2, 2, "ch") == 0 ||
                                          plural.compare(plural.size() - 2, 2, "sh") == 0);
    plural += es ? "es" : "s";
    return std::string(count <= 8 ? kNumbers[count] : std::to_string(count).c_str()) + " " + plural + tail;
}

// The one or two pieces that tell what a room is: the first kinds placed in it (a role places its defining piece
// first), with how many there are.
std::string notablePieces(const GeneratedMap& m, int number) {
    std::vector<std::pair<std::string, int>> kinds;
    for (const auto& p : m.props) {
        if (m.regionAt(static_cast<int>(p.x + p.w / 2), static_cast<int>(p.y + p.h / 2)) != number) continue;
        if (pieceWords(p.kind, 1).empty()) continue;
        const auto it = std::find_if(kinds.begin(), kinds.end(), [&](const auto& k) { return k.first == p.kind; });
        if (it == kinds.end())
            kinds.emplace_back(p.kind, 1);
        else
            ++it->second;
    }
    if (kinds.empty()) return "";
    std::string text = pieceWords(kinds[0].first, kinds[0].second);
    if (kinds.size() > 1) text += " and " + pieceWords(kinds[1].first, kinds[1].second);
    text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text + ".";
}

} // namespace

void generateRoomKey(GeneratedMap& m, int number, int partyLevel, int partySize,
                     const std::vector<KeyCandidate>& bestiary, std::uint32_t seed) {
    if (number < 1 || number > static_cast<int>(m.rooms.size())) return;
    GenRoom& room = m.rooms[static_cast<std::size_t>(number - 1)];
    KeyRng rng(seed * 31u + static_cast<std::uint32_t>(number) * 7919u);
    const int level = std::clamp(partyLevel, 1, 20);
    std::string text = rng.pick(features(m));
    if (const std::string pieces = notablePieces(m, number); !pieces.empty()) text = pieces;
    room.monsters.clear();
    const double roll = rng.unit();
    const bool quiet = number == 1;
    if (!quiet && roll < 0.45) { // monsters: a medium fight's XP
        const int budget = keyXpPerCharacter(level) * std::clamp(partySize, 1, 8);
        const auto envs = mapEnvironments(m);
        std::vector<const KeyCandidate*> fits, any;
        for (const auto& c : bestiary) {
            if (c.xp <= 0 || c.xp > budget || c.xp * 8 < budget / 2) continue;
            any.push_back(&c);
            if (std::any_of(c.environments.begin(), c.environments.end(),
                            [&](const std::string& e) { return std::find(envs.begin(), envs.end(), e) != envs.end(); }))
                fits.push_back(&c);
        }
        const auto& pool = fits.empty() ? any : fits;
        if (!pool.empty()) {
            const KeyCandidate& c = *rng.pick(pool);
            const int count = std::clamp(budget / std::max(1, c.xp), 1, 8);
            room.monsters.emplace_back(c.key, count);
            text += " Monsters: " + (count > 1 ? std::to_string(count) + " \xc3\x97 " : std::string()) + c.name + ".";
        }
    } else if (!quiet && roll < 0.65) { // a trap
        const int dc = 10 + (level - 1) / 4 * 2 + rng.range(0, 2);
        text += " Trap: " + rng.pick(kTraps) + " (spot DC " + std::to_string(dc) + ", DC " + std::to_string(dc) +
                " save, " + tierDice(level) + " damage).";
    } else if (roll < 0.85) { // treasure
        const int gp = (rng.range(2, 12)) * (level <= 4 ? 10 : level <= 10 ? 50 : level <= 16 ? 250 : 1000);
        text += " Treasure: " + std::to_string(gp) + " gp" + (rng.unit() < 0.4 ? " and " + rng.pick(kItems) : "") + ".";
    }
    room.key = text;
}

void generateMapKey(GeneratedMap& m, int partyLevel, int partySize, const std::vector<KeyCandidate>& bestiary,
                    std::uint32_t seed) {
    for (int n = 1; n <= static_cast<int>(m.rooms.size()); ++n)
        generateRoomKey(m, n, partyLevel, partySize, bestiary, seed);
}

} // namespace dnd
