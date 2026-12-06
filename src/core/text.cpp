#include "core/text.h"

#include <algorithm>
#include <cctype>

namespace dnd {

namespace {
char lowerChar(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
} // namespace

std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::string toLower(std::string s) {
    for (char& c : s) c = lowerChar(c);
    return s;
}

bool equalsIgnoreCase(const std::string& a, const std::string& b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return lowerChar(x) == lowerChar(y); });
}

bool startsWith(const std::string& s, const std::string& prefix) { return s.rfind(prefix, 0) == 0; }

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool containsIgnoreCase(const std::string& text, const std::string& query) {
    if (query.empty()) return true;
    return toLower(text).find(toLower(query)) != std::string::npos;
}

int fuzzyScore(const std::string& text, const std::string& query) {
    int score = 0, streak = 0;
    std::size_t t = 0;
    bool any = false;
    for (char qc : query) {
        if (std::isspace(static_cast<unsigned char>(qc))) continue;
        any = true;
        const char q = lowerChar(qc);
        bool found = false;
        for (; t < text.size(); ++t) {
            if (lowerChar(text[t]) != q) {
                streak = 0;
                continue;
            }
            const bool wordStart = t == 0 || !std::isalnum(static_cast<unsigned char>(text[t - 1]));
            score += 1 + streak * 2 + (wordStart ? 3 : 0);
            ++streak;
            ++t;
            found = true;
            break;
        }
        if (!found) return -1;
    }
    return any ? score : 0;
}

} // namespace dnd
