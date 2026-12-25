#include "core/text_diff.h"

#include <algorithm>
#include <cstdint>

namespace dnd {
namespace {
using Kind = DiffLine::Kind;

std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        out.push_back(text.substr(at, end - at));
        if (!out.back().empty() && out.back().back() == '\r') out.back().pop_back();
        at = end + 1;
    }
    return out;
}
} // namespace

std::vector<DiffLine> diffLines(const std::string& before, const std::string& after, std::size_t context) {
    const auto a = linesOf(before), b = linesOf(after);
    std::size_t head = 0, tail = 0;
    while (head < std::min(a.size(), b.size()) && a[head] == b[head]) ++head;
    while (tail < std::min(a.size(), b.size()) - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
    const std::size_t n = a.size() - head - tail, m = b.size() - head - tail;
    if (!n && !m) return {};

    std::vector<DiffLine> all;
    for (std::size_t i = 0; i < head; ++i) all.push_back({Kind::Same, a[i], 0});
    if (n * m > 4'000'000) { // too much for the table: the middle as one change
        for (std::size_t i = 0; i < n; ++i) all.push_back({Kind::Removed, a[head + i], 0});
        for (std::size_t j = 0; j < m; ++j) all.push_back({Kind::Added, b[head + j], 0});
    } else {
        // The longest run of common lines from (i, j) to the end.
        std::vector<std::uint32_t> common((n + 1) * (m + 1), 0);
        const auto at = [&](std::size_t i, std::size_t j) -> std::uint32_t& { return common[i * (m + 1) + j]; };
        for (std::size_t i = n; i-- > 0;)
            for (std::size_t j = m; j-- > 0;)
                at(i, j) = a[head + i] == b[head + j] ? at(i + 1, j + 1) + 1 : std::max(at(i + 1, j), at(i, j + 1));
        for (std::size_t i = 0, j = 0; i < n || j < m;) {
            if (i < n && j < m && a[head + i] == b[head + j]) {
                all.push_back({Kind::Same, a[head + i], 0});
                ++i, ++j;
            } else if (i < n && (j == m || at(i + 1, j) >= at(i, j + 1)))
                all.push_back({Kind::Removed, a[head + i++], 0});
            else
                all.push_back({Kind::Added, b[head + j++], 0});
        }
    }
    for (std::size_t i = 0; i < tail; ++i) all.push_back({Kind::Same, a[a.size() - tail + i], 0});

    std::vector<char> shown(all.size(), 0);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].kind != Kind::Same)
            for (std::size_t k = i > context ? i - context : 0; k <= std::min(i + context, all.size() - 1); ++k)
                shown[k] = 1;
    std::vector<DiffLine> out;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (shown[i])
            out.push_back(std::move(all[i]));
        else if (!out.empty() && out.back().kind == Kind::Gap)
            ++out.back().skipped;
        else
            out.push_back({Kind::Gap, "", 1});
    }
    return out;
}

} // namespace dnd
