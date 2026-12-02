#pragma once

// Back / forward history of places in the app (a page, a tab, a note, a reference entry),
// encoded by the UI as strings. Like a browser: visiting something new drops the forward part.

#include <string>
#include <vector>

namespace dnd {

class NavHistory {
public:
    explicit NavHistory(std::size_t limit = 50) : limit_(limit) {}

    // Records `place` as the current one (nothing if it already is; "" is ignored).
    void visit(const std::string& place);
    bool canGoBack() const { return position_ > 0; }
    bool canGoForward() const { return position_ + 1 < static_cast<int>(places_.size()); }
    // Moves and returns the place to show ("" if there is none).
    std::string back();
    std::string forward();
    std::string jump(int index); // to places()[index]

    const std::vector<std::string>& places() const { return places_; }
    int position() const { return position_; }
    std::string current() const;

private:
    std::vector<std::string> places_;
    int position_ = -1;
    std::size_t limit_;
};

} // namespace dnd
