#pragma once

// Forgiving readers for JSON fields (5etools data, D&D Beyond exports, the app's own files): a missing field, a
// field of another type or a value that isn't an object gives the fallback instead of throwing.

#include <nlohmann/json.hpp>

#include <string>

namespace dnd {

// The field when it's a string.
std::string jsonString(const nlohmann::json& j, const char* key, const std::string& fallback = "");
// The field when it's a string, or an integer written out ("cr": 5 -> "5").
std::string jsonText(const nlohmann::json& j, const char* key, const std::string& fallback = "");
// The field when it's a number (decimals cut off), or with acceptStrings a string starting with one ("12 ft").
int jsonInt(const nlohmann::json& j, const char* key, int fallback = 0, bool acceptStrings = false);
// True only when the field is the boolean true.
bool jsonFlag(const nlohmann::json& j, const char* key);

} // namespace dnd
