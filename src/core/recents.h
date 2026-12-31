#pragma once

// Short lists of keys kept in one line of the settings: what was used last, and favorites (#544).

#include <cstddef>
#include <string>
#include <vector>

namespace dnd {

std::vector<std::string> keyList(const std::string& line); // between "|"
std::string keyLine(const std::vector<std::string>& keys);

// `key` was used. It goes to the front, but one of the first `shown` keeps its place, so nothing moves under the
// mouse. At most `most` stay. False when nothing changed.
bool useKey(std::string& line, const std::string& key, std::size_t shown, std::size_t most);

bool hasKey(const std::string& line, const std::string& key);
void toggleKey(std::string& line, const std::string& key); // a new one goes last

} // namespace dnd
