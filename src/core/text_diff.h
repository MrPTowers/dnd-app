#pragma once

// What changed between two texts, line by line, for previews.

#include <cstddef>
#include <string>
#include <vector>

namespace dnd {

struct DiffLine {
    enum class Kind { Same, Removed, Added, Gap }; // Gap: lines left out, both sides have them
    Kind kind = Kind::Same;
    std::string text;
    std::size_t skipped = 0; // a gap's lines
};

// From `before` to `after`, with `context` unchanged lines around each change. Empty when they're the same.
std::vector<DiffLine> diffLines(const std::string& before, const std::string& after, std::size_t context = 2);

} // namespace dnd
