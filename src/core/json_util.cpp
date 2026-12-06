#include "core/json_util.h"

#include <cstdlib>

namespace dnd {

using json = nlohmann::json;

namespace {
const json* field(const json& j, const char* key) {
    if (!j.is_object()) return nullptr;
    const auto it = j.find(key);
    return it == j.end() ? nullptr : &*it;
}
} // namespace

std::string jsonString(const json& j, const char* key, const std::string& fallback) {
    const json* v = field(j, key);
    return v && v->is_string() ? v->get<std::string>() : fallback;
}

std::string jsonText(const json& j, const char* key, const std::string& fallback) {
    const json* v = field(j, key);
    if (v && v->is_string()) return v->get<std::string>();
    if (v && v->is_number_integer()) return std::to_string(v->get<long long>());
    return fallback;
}

int jsonInt(const json& j, const char* key, int fallback, bool acceptStrings) {
    const json* v = field(j, key);
    if (!v) return fallback;
    if (v->is_number_integer()) return static_cast<int>(v->get<long long>());
    if (v->is_number()) return static_cast<int>(v->get<double>());
    if (acceptStrings && v->is_string()) {
        const std::string& t = v->get_ref<const std::string&>();
        char* end = nullptr;
        const long n = std::strtol(t.c_str(), &end, 10);
        return end != t.c_str() ? static_cast<int>(n) : fallback;
    }
    return fallback;
}

bool jsonFlag(const json& j, const char* key) {
    const json* v = field(j, key);
    return v && v->is_boolean() && v->get<bool>();
}

} // namespace dnd
