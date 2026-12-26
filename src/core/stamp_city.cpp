// All buildings for city maps (#263). Each stands with its front to +y and shows from every side, because it's turned
// to face its street, and from straight above too.

#include "core/stamp_city.h"

#include "core/stamp_city_parts.h"

#include <vector>

namespace dnd::stamps {

const std::vector<Stamp>& city() {
    static const std::vector<Stamp> all = [] {
        std::vector<Stamp> every;
        for (const auto* group : {&cityTrade(), &cityRule(), &cityHarbor(), &cityOpen()})
            every.insert(every.end(), group->begin(), group->end());
        return every;
    }();
    return all;
}

} // namespace dnd::stamps
