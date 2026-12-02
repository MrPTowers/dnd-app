#include "core/talespire_follow.h"

#include "core/text.h"

#include <algorithm>
#include <cctype>

namespace dnd {

namespace {
std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}
} // namespace

std::string cleanCreatureName(const std::string& name) {
    std::string out;
    bool inTag = false;
    for (const char c : name) {
        if (c == '<')
            inTag = true;
        else if (c == '>' && inTag)
            inTag = false;
        else if (!inTag)
            out += c;
    }
    return trim(out);
}

std::string baseCreatureName(const std::string& name) {
    std::string base = trim(name);
    if (!base.empty() && base.back() == ')') { // "Goblin (2)"
        const auto open = base.rfind('(');
        if (open != std::string::npos &&
            std::all_of(base.begin() + static_cast<std::ptrdiff_t>(open) + 1, base.end() - 1,
                        [](unsigned char c) { return std::isdigit(c); }) &&
            open + 2 < base.size())
            base = trim(base.substr(0, open));
    }
    std::size_t end = base.size();
    while (end > 0 && std::isdigit(static_cast<unsigned char>(base[end - 1]))) --end;
    if (end < base.size() && end > 0 && (base[end - 1] == ' ' || base[end - 1] == '#')) {
        std::string stripped = trim(base.substr(0, end));
        if (!stripped.empty() && stripped.back() == '#') stripped = trim(stripped.substr(0, stripped.size() - 1));
        if (!stripped.empty()) base = stripped;
    }
    return base;
}

FollowResult followTaleSpire(std::vector<Combatant>& combatants, const std::vector<TaleSpireTurn>& queue,
                             int activeItem) {
    FollowResult result;
    std::vector<bool> used(combatants.size(), false);
    std::vector<int> linked(queue.size(), -1); // combatant index per queue item
    // By TaleSpire id first, then by name for combatants not linked to any mini yet.
    for (std::size_t q = 0; q < queue.size(); ++q)
        for (std::size_t i = 0; i < combatants.size(); ++i)
            if (!used[i] && !queue[q].id.empty() && combatants[i].taleSpireId == queue[q].id) {
                used[i] = true;
                linked[q] = static_cast<int>(i);
                break;
            }
    for (std::size_t q = 0; q < queue.size(); ++q) {
        if (linked[q] >= 0) continue;
        const std::string name = lower(queue[q].name);
        for (std::size_t i = 0; i < combatants.size(); ++i)
            if (!used[i] && combatants[i].taleSpireId.empty() && !combatants[i].isLair &&
                lower(combatants[i].name) == name) {
                used[i] = true;
                linked[q] = static_cast<int>(i);
                combatants[i].taleSpireId = queue[q].id;
                break;
            }
        if (linked[q] < 0) result.missing.push_back(q);
    }
    std::vector<Combatant> ordered;
    ordered.reserve(combatants.size());
    for (std::size_t q = 0; q < queue.size(); ++q) {
        if (linked[q] < 0) continue;
        if (static_cast<int>(q) == activeItem) result.activeIndex = static_cast<int>(ordered.size());
        ordered.push_back(combatants[static_cast<std::size_t>(linked[q])]);
    }
    for (std::size_t i = 0; i < combatants.size(); ++i)
        if (!used[i]) ordered.push_back(combatants[i]);
    combatants = std::move(ordered);
    return result;
}

} // namespace dnd
