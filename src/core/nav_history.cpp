#include "core/nav_history.h"

namespace dnd {

void NavHistory::visit(const std::string& place) {
    if (place.empty() || place == current()) return;
    places_.resize(static_cast<std::size_t>(position_) + 1); // position_ -1 wraps to 0
    places_.push_back(place);
    if (places_.size() > limit_) places_.erase(places_.begin());
    position_ = static_cast<int>(places_.size()) - 1;
}

std::string NavHistory::back() { return canGoBack() ? jump(position_ - 1) : std::string(); }

std::string NavHistory::forward() { return canGoForward() ? jump(position_ + 1) : std::string(); }

std::string NavHistory::jump(int index) {
    if (index < 0 || index >= static_cast<int>(places_.size())) return "";
    position_ = index;
    return places_[static_cast<std::size_t>(index)];
}

std::string NavHistory::current() const {
    return position_ >= 0 && position_ < static_cast<int>(places_.size()) ? places_[static_cast<std::size_t>(position_)]
                                                                          : std::string();
}

} // namespace dnd
