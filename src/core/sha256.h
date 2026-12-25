#pragma once

#include <string>

namespace dnd {

// SHA-256 of `data` as 64 lower-case hex digits.
std::string sha256(const std::string& data);

} // namespace dnd
