#include "core/own_background.h"

#include <cstdint>
#include <cstdio>

#include <nlohmann/json.hpp>

namespace dnd {

namespace {
constexpr const char* kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string op(const std::string& actionJson, nlohmann::json& j) {
    j = nlohmann::json::parse(actionJson, nullptr, false);
    return j.is_object() && j.contains("op") && j["op"].is_string() ? j["op"].get<std::string>() : std::string();
}
} // namespace

bool isLookUploadAction(const std::string& actionJson) {
    nlohmann::json j;
    return op(actionJson, j) == "lookUpload";
}

std::optional<std::string> lookUploadJpeg(const std::string& actionJson) {
    nlohmann::json j;
    if (op(actionJson, j) != "lookUpload" || !j.contains("data") || !j["data"].is_string()) return std::nullopt;
    std::string data = j["data"].get<std::string>();
    if (data.rfind("data:", 0) == 0) {
        const auto comma = data.find(',');
        if (comma == std::string::npos || data.compare(0, comma, "data:image/jpeg;base64") != 0) return std::nullopt;
        data.erase(0, comma + 1);
    }
    if (data.size() > kMaxOwnBackgroundBytes / 3 * 4 + 8) return std::nullopt;
    auto bytes = base64Decode(data);
    if (!bytes || bytes->size() < 4 || bytes->size() > kMaxOwnBackgroundBytes ||
        static_cast<unsigned char>((*bytes)[0]) != 0xff || static_cast<unsigned char>((*bytes)[1]) != 0xd8)
        return std::nullopt;
    return bytes;
}

std::string ownBackgroundId(const std::string& jpeg) {
    std::uint32_t h = 2166136261u; // FNV-1a
    for (const unsigned char c : jpeg) h = (h ^ c) * 16777619u;
    char buf[16];
    std::snprintf(buf, sizeof buf, "own-%08x", static_cast<unsigned>(h));
    return buf;
}

bool isOwnBackgroundId(const std::string& id) {
    if (id.size() != 12 || id.rfind("own-", 0) != 0) return false;
    for (std::size_t i = 4; i < id.size(); ++i)
        if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f'))) return false;
    return true;
}

std::string ownBackgroundFile(const std::string& id) { return "backgrounds/" + id + ".jpg"; }

std::string base64Encode(const std::string& data) {
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < data.size(); i += 3) {
        std::uint32_t n = static_cast<unsigned char>(data[i]) << 16;
        if (i + 1 < data.size()) n |= static_cast<unsigned char>(data[i + 1]) << 8;
        if (i + 2 < data.size()) n |= static_cast<unsigned char>(data[i + 2]);
        out += kDigits[(n >> 18) & 63];
        out += kDigits[(n >> 12) & 63];
        out += i + 1 < data.size() ? kDigits[(n >> 6) & 63] : '=';
        out += i + 2 < data.size() ? kDigits[n & 63] : '=';
    }
    return out;
}

std::optional<std::string> base64Decode(const std::string& text) {
    std::string out;
    out.reserve(text.size() / 4 * 3);
    std::uint32_t n = 0;
    int bits = 0;
    for (const char ch : text) {
        if (ch == '=' || ch == '\n' || ch == '\r') continue;
        int v = -1;
        if (ch >= 'A' && ch <= 'Z')
            v = ch - 'A';
        else if (ch >= 'a' && ch <= 'z')
            v = ch - 'a' + 26;
        else if (ch >= '0' && ch <= '9')
            v = ch - '0' + 52;
        else if (ch == '+')
            v = 62;
        else if (ch == '/')
            v = 63;
        if (v < 0) return std::nullopt;
        n = (n << 6) | static_cast<std::uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((n >> bits) & 0xff);
        }
    }
    return out;
}

} // namespace dnd
