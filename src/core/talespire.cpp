#include "core/talespire.h"

#include <cctype>
#include <cstdio>
#include <regex>

namespace dnd {

namespace {

std::string encodeName(const std::string& name) {
    std::string out;
    for (const unsigned char c : name) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '(' || c == ')' || c == '\'') {
            out += static_cast<char>(c);
        } else if (c == ':' || c == '/' || c == '?' || c == '#') {
            continue; // would end the name early
        } else {
            char buffer[4];
            std::snprintf(buffer, sizeof(buffer), "%%%02X", c);
            out += buffer;
        }
    }
    return out;
}

} // namespace

std::optional<TaleSpireRoll> taleSpireRoll(const std::string& name, const std::string& formula) {
    std::string f;
    for (const unsigned char c : formula)
        if (!std::isspace(c)) f += static_cast<char>(std::tolower(c));
    if (f.empty()) return std::nullopt;
    TaleSpireRoll roll;
    // Advantage / disadvantage on a d20: TaleSpire rolls both dice, the players read the result.
    static const std::regex advantage(R"(2d20k([hl])1?([+-]\d+)?)");
    std::smatch m;
    if (std::regex_match(f, m, advantage)) {
        roll.dice = "2d20" + m[2].str();
        roll.note = m[1] == "h" ? "advantage: keep the highest d20" : "disadvantage: keep the lowest d20";
    } else {
        static const std::regex sum(R"([+-]?(\d*d\d+|\d+)([+-](\d*d\d+|\d+))*)");
        if (!std::regex_match(f, sum)) return std::nullopt;
        roll.dice = f[0] == '+' ? f.substr(1) : f;
        // A bare "d20" becomes "1d20" (TaleSpire wants a count).
        roll.dice = std::regex_replace(roll.dice, std::regex(R"((^|[+-])d)"), "$011d");
    }
    roll.url = "talespire://dice/" + (name.empty() ? std::string() : encodeName(name) + ":") + roll.dice;
    return roll;
}

} // namespace dnd
