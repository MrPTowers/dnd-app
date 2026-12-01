#include "core/dice.h"

#include <cctype>

namespace dnd {

namespace {
class DiceParser {
public:
    DiceParser(const std::string& text, Rng& rng) : text_(text), rng_(rng) {}

    std::optional<int> parse() {
        auto value = expression();
        skipSpaces();
        if (!value || pos_ != text_.size()) return std::nullopt;
        return value;
    }

private:
    // expression := term (('+' | '-') term)*
    std::optional<int> expression() {
        auto value = term();
        while (value) {
            skipSpaces();
            if (pos_ >= text_.size() || (text_[pos_] != '+' && text_[pos_] != '-')) break;
            const char op = text_[pos_++];
            const auto rhs = term();
            if (!rhs) return std::nullopt;
            value = op == '+' ? *value + *rhs : *value - *rhs;
        }
        return value;
    }

    // term := factor ('*' factor)*
    std::optional<int> term() {
        auto value = factor();
        while (value) {
            skipSpaces();
            if (pos_ >= text_.size() || (text_[pos_] != '*' && text_[pos_] != 'x')) break;
            ++pos_;
            const auto rhs = factor();
            if (!rhs) return std::nullopt;
            value = *value * *rhs;
        }
        return value;
    }

    // factor := [N] 'd' M | N
    std::optional<int> factor() {
        skipSpaces();
        const auto count = number();
        if (pos_ < text_.size() && (text_[pos_] == 'd' || text_[pos_] == 'D')) {
            ++pos_;
            const auto sides = number();
            if (!sides || *sides <= 0) return std::nullopt;
            const int n = count.value_or(1);
            if (n < 0 || n > 1000) return std::nullopt;
            int total = 0;
            for (int i = 0; i < n; ++i) total += rng_.die(*sides);
            return total;
        }
        return count;
    }

    std::optional<int> number() {
        const std::size_t start = pos_;
        long value = 0;
        while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
            value = value * 10 + (text_[pos_++] - '0');
            if (value > 1000000) return std::nullopt;
        }
        if (pos_ == start) return std::nullopt;
        return static_cast<int>(value);
    }

    void skipSpaces() {
        while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_]))) ++pos_;
    }

    const std::string& text_;
    Rng& rng_;
    std::size_t pos_ = 0;
};
} // namespace

std::optional<int> rollDice(const std::string& expression, Rng& rng) {
    return DiceParser(expression, rng).parse();
}

} // namespace dnd
