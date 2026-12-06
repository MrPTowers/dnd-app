#pragma once

#include <string>

namespace dnd {

std::string trim(const std::string& s);
std::string toLower(std::string s);
bool equalsIgnoreCase(const std::string& a, const std::string& b);
bool startsWith(const std::string& s, const std::string& prefix);
bool endsWith(const std::string& s, const std::string& suffix);

// True if query is empty or appears in text, ignoring case.
bool containsIgnoreCase(const std::string& text, const std::string& query);

// Fuzzy match for search boxes and the command palette: every character of query must
// appear in text in order (ignoring case and spaces). Returns -1 for no match, otherwise a
// score where higher is better (consecutive characters and word starts score more).
int fuzzyScore(const std::string& text, const std::string& query);

} // namespace dnd
