#include "core/dice_roller.h"

#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numeric>
#include <set>
#include <sstream>

namespace dnd {

namespace {

constexpr int kMaxDice = 1000;
constexpr int kMaxSides = 10000;
constexpr int kMaxChain = 100; // explosions / rerolls per die

enum class Cmp { None, Gt, Ge, Lt, Le, Eq };

struct Condition {
    Cmp cmp = Cmp::None;
    int value = 0;
    bool test(int v) const {
        switch (cmp) {
        case Cmp::Gt: return v > value;
        case Cmp::Ge: return v >= value;
        case Cmp::Lt: return v < value;
        case Cmp::Le: return v <= value;
        case Cmp::Eq: return v == value;
        default: return false;
        }
    }
};

enum class Keep { None, Highest, Lowest, DropHighest, DropLowest };

} // namespace

struct DiceExpression::Node {
    enum class Kind { Number, Dice, Add, Sub, Mul, Div, Neg };
    Kind kind = Kind::Number;
    int number = 0;
    // Dice
    int count = 1;
    int sides = 6;
    bool fudge = false;
    Keep keep = Keep::None;
    int keepCount = 1;
    bool explode = false, compound = false;
    Condition explodeOn; // None = on max
    bool reroll = false, rerollOnce = false;
    Condition rerollOn; // None = on min
    bool unique = false;
    Condition success; // None = sum the dice
    std::string notation;
    std::shared_ptr<const Node> left, right;

    int minFace() const { return fudge ? -1 : 1; }
    int maxFace() const { return fudge ? 1 : sides; }
};

using Node = DiceExpression::Node;
using NodePtr = std::shared_ptr<const Node>;

namespace {

// ---- Parser ----------------------------------------------------------------------------------

class Parser {
public:
    explicit Parser(const std::string& text) : t_(text) {}

    NodePtr parse(std::string& error) {
        NodePtr root = expression();
        skip();
        if (!root || pos_ != t_.size()) {
            error = error_.empty() ? "unexpected \"" + t_.substr(std::min(pos_, t_.size())) + "\"" : error_;
            return nullptr;
        }
        return root;
    }

private:
    void skip() {
        while (pos_ < t_.size() && std::isspace(static_cast<unsigned char>(t_[pos_]))) ++pos_;
    }
    bool peek(char c) {
        skip();
        return pos_ < t_.size() && t_[pos_] == c;
    }
    bool accept(const char* s) {
        skip();
        const std::size_t n = std::char_traits<char>::length(s);
        if (t_.compare(pos_, n, s) != 0) return false;
        pos_ += n;
        return true;
    }
    std::optional<int> number() {
        std::size_t start = pos_;
        long v = 0;
        while (pos_ < t_.size() && std::isdigit(static_cast<unsigned char>(t_[pos_]))) {
            v = v * 10 + (t_[pos_++] - '0');
            if (v > 1000000) return fail("number too large");
        }
        if (pos_ == start) return std::nullopt;
        return static_cast<int>(v);
    }
    std::nullopt_t fail(const std::string& message) {
        if (error_.empty()) error_ = message;
        return std::nullopt;
    }

    NodePtr binary(Node::Kind kind, NodePtr l, NodePtr r) {
        auto n = std::make_shared<Node>();
        n->kind = kind;
        n->left = std::move(l);
        n->right = std::move(r);
        return n;
    }

    NodePtr expression() {
        NodePtr l = term();
        while (l) {
            if (accept("+"))
                l = binary(Node::Kind::Add, l, term());
            else if (accept("-"))
                l = binary(Node::Kind::Sub, l, term());
            else
                break;
            if (!l->right) return nullptr;
        }
        return l;
    }

    NodePtr term() {
        NodePtr l = factor();
        while (l) {
            if (accept("*"))
                l = binary(Node::Kind::Mul, l, factor());
            else if (accept("/"))
                l = binary(Node::Kind::Div, l, factor());
            else
                break;
            if (!l->right) return nullptr;
        }
        return l;
    }

    NodePtr factor() {
        skip();
        if (accept("-")) {
            NodePtr inner = factor();
            if (!inner) return nullptr;
            auto n = std::make_shared<Node>();
            n->kind = Node::Kind::Neg;
            n->left = inner;
            return n;
        }
        if (accept("(")) {
            NodePtr inner = expression();
            if (!inner || !accept(")")) {
                fail("missing \")\"");
                return nullptr;
            }
            return inner;
        }
        const std::size_t start = pos_;
        const auto count = number();
        if (!error_.empty()) return nullptr;
        if (pos_ < t_.size() && (t_[pos_] == 'd' || t_[pos_] == 'D')) return dice(count.value_or(1), start);
        if (!count) {
            fail(pos_ < t_.size() ? "unexpected \"" + std::string(1, t_[pos_]) + "\"" : "expression ends too early");
            return nullptr;
        }
        auto n = std::make_shared<Node>();
        n->kind = Node::Kind::Number;
        n->number = *count;
        return n;
    }

    Condition condition(Condition fallback) {
        Condition c = fallback;
        Cmp cmp = Cmp::None;
        if (accept(">="))
            cmp = Cmp::Ge;
        else if (accept("<="))
            cmp = Cmp::Le;
        else if (accept(">"))
            cmp = Cmp::Gt;
        else if (accept("<"))
            cmp = Cmp::Lt;
        else if (accept("="))
            cmp = Cmp::Eq;
        const std::size_t before = pos_;
        const auto v = number();
        if (v) return {cmp == Cmp::None ? Cmp::Eq : cmp, *v};
        if (cmp != Cmp::None) {
            pos_ = before;
            fail("comparison needs a number");
        }
        return c;
    }

    NodePtr dice(int count, std::size_t start) {
        ++pos_; // 'd'
        auto n = std::make_shared<Node>();
        n->kind = Node::Kind::Dice;
        n->count = count;
        if (accept("%"))
            n->sides = 100;
        else if (accept("F") || accept("f"))
            n->fudge = true;
        else if (const auto s = number())
            n->sides = *s;
        else {
            fail("dice need a number of sides (e.g. d6)");
            return nullptr;
        }
        if (n->count < 1 || n->count > kMaxDice) return fail("1 to 1000 dice per term"), nullptr;
        if (!n->fudge && (n->sides < 1 || n->sides > kMaxSides)) return fail("dice need 1 to 10000 sides"), nullptr;

        // Modifiers, in any order.
        while (true) {
            if (accept("kl")) { // before "k", which means kh
                n->keep = Keep::Lowest;
                n->keepCount = number().value_or(1);
            } else if (accept("kh") || accept("k")) {
                n->keep = Keep::Highest;
                n->keepCount = number().value_or(1);
            } else if (accept("dh")) {
                n->keep = Keep::DropHighest;
                n->keepCount = number().value_or(1);
            } else if (accept("dl")) {
                n->keep = Keep::DropLowest;
                n->keepCount = number().value_or(1);
            } else if (accept("!!")) {
                n->explode = n->compound = true;
                n->explodeOn = condition({});
            } else if (accept("!")) {
                n->explode = true;
                n->explodeOn = condition({});
            } else if (accept("ro")) {
                n->reroll = n->rerollOnce = true;
                n->rerollOn = condition({});
            } else if (accept("r")) {
                n->reroll = true;
                n->rerollOn = condition({});
            } else if (accept("u")) {
                n->unique = true;
            } else if (peek('>') || peek('<') || peek('=')) {
                n->success = condition({});
                if (n->success.cmp == Cmp::None) return nullptr;
            } else {
                break;
            }
            if (!error_.empty()) return nullptr;
        }
        // An explosion that always triggers would never end.
        if (n->explode) {
            Condition on = n->explodeOn.cmp == Cmp::None ? Condition{Cmp::Eq, n->maxFace()} : n->explodeOn;
            bool always = true;
            for (int v = n->minFace(); v <= n->maxFace() && always; ++v) always = on.test(v);
            if (always) return fail("that explosion would never stop"), nullptr;
        }
        if (n->reroll) {
            Condition on = n->rerollOn.cmp == Cmp::None ? Condition{Cmp::Eq, n->minFace()} : n->rerollOn;
            bool always = true;
            for (int v = n->minFace(); v <= n->maxFace() && always; ++v) always = on.test(v);
            if (always && !n->rerollOnce) return fail("that reroll would never stop"), nullptr;
        }
        n->notation = trim(t_.substr(start, pos_ - start));
        return n;
    }

    const std::string& t_;
    std::size_t pos_ = 0;
    std::string error_;
};

// ---- Rolling -----------------------------------------------------------------------------------

int rollFace(const Node& n, Rng& rng) { return n.fudge ? rng.uniform(-1, 1) : rng.uniform(1, n.sides); }

DiceTermRoll rollTerm(const Node& n, Rng& rng) {
    DiceTermRoll term;
    term.notation = n.notation;
    const Condition explodeOn = n.explodeOn.cmp == Cmp::None ? Condition{Cmp::Eq, n.maxFace()} : n.explodeOn;
    const Condition rerollOn = n.rerollOn.cmp == Cmp::None ? Condition{Cmp::Eq, n.minFace()} : n.rerollOn;

    auto rollOne = [&](std::vector<DieRoll>& out) {
        int v = rollFace(n, rng);
        if (n.reroll) {
            for (int tries = 0; rerollOn.test(v) && tries < kMaxChain; ++tries) {
                out.push_back({v, n.sides, false, false, true});
                v = rollFace(n, rng);
                if (n.rerollOnce) break;
            }
        }
        DieRoll die{v, n.sides};
        if (n.explode && explodeOn.test(v)) {
            if (n.compound) {
                int extra = v;
                for (int chain = 0; explodeOn.test(extra) && chain < kMaxChain; ++chain) {
                    extra = rollFace(n, rng);
                    die.value += extra;
                }
                die.exploded = true;
                out.push_back(die);
            } else {
                die.exploded = true;
                out.push_back(die);
                int next = rollFace(n, rng);
                for (int chain = 0; chain < kMaxChain; ++chain) {
                    const bool again = explodeOn.test(next);
                    out.push_back({next, n.sides, true, again});
                    if (!again) break;
                    next = rollFace(n, rng);
                }
            }
        } else {
            out.push_back(die);
        }
    };

    for (int i = 0; i < n.count; ++i) rollOne(term.dice);

    if (n.unique) {
        // Reroll dice whose value already appeared (as far as the die size allows).
        for (int pass = 0; pass < kMaxChain; ++pass) {
            std::set<int> seen;
            bool changed = false;
            for (std::size_t i = 0; i < term.dice.size(); ++i) {
                DieRoll& d = term.dice[i];
                if (d.discarded) continue;
                if (seen.insert(d.value).second) continue;
                if (static_cast<int>(seen.size()) >= n.maxFace() - n.minFace() + 1) break; // no unique value left
                DieRoll old = d;
                old.discarded = true;
                d.value = rollFace(n, rng);
                term.dice.insert(term.dice.begin() + static_cast<std::ptrdiff_t>(i), old);
                changed = true;
                break;
            }
            if (!changed) break;
        }
    }

    // Keep / drop among the dice that count.
    std::vector<std::size_t> live;
    for (std::size_t i = 0; i < term.dice.size(); ++i)
        if (!term.dice[i].discarded) live.push_back(i);
    if (n.keep != Keep::None) {
        std::stable_sort(live.begin(), live.end(), [&](std::size_t a, std::size_t b) {
            return term.dice[a].value > term.dice[b].value; // highest first
        });
        const int k = std::clamp(n.keepCount, 0, static_cast<int>(live.size()));
        for (std::size_t r = 0; r < live.size(); ++r) {
            const int rank = static_cast<int>(r); // 0 = highest
            const int fromBottom = static_cast<int>(live.size()) - 1 - rank;
            bool keep = true;
            switch (n.keep) {
            case Keep::Highest: keep = rank < k; break;
            case Keep::Lowest: keep = fromBottom < k; break;
            case Keep::DropHighest: keep = rank >= k; break;
            case Keep::DropLowest: keep = fromBottom >= k; break;
            default: break;
            }
            term.dice[live[r]].kept = keep;
        }
    }
    for (auto& d : term.dice) {
        d.natMax = !d.discarded && d.value == n.maxFace() && !n.compound;
        d.natMin = !d.discarded && d.value == n.minFace();
        if (d.discarded) d.kept = false;
    }
    if (n.success.cmp != Cmp::None) {
        term.countsSuccesses = true;
        for (auto& d : term.dice)
            if (d.kept && n.success.test(d.value)) {
                d.success = true;
                ++term.value;
            }
    } else {
        for (const auto& d : term.dice)
            if (d.kept) term.value += d.value;
    }
    return term;
}

int evaluate(const Node& n, Rng& rng, std::vector<DiceTermRoll>& terms, std::string& text) {
    switch (n.kind) {
    case Node::Kind::Number: text += std::to_string(n.number); return n.number;
    case Node::Kind::Dice: {
        DiceTermRoll term = rollTerm(n, rng);
        text += term.notation + " [";
        bool first = true;
        for (const auto& d : term.dice) {
            if (!first) text += ", ";
            first = false;
            if (d.discarded)
                text += "~~" + std::to_string(d.value) + "~~";
            else if (!d.kept)
                text += "(" + std::to_string(d.value) + ")";
            else
                text += std::to_string(d.value) + (d.exploded ? "!" : "") + (d.success ? "*" : "");
        }
        text += "]";
        if (term.countsSuccesses) text += "=" + std::to_string(term.value);
        const int v = term.value;
        terms.push_back(std::move(term));
        return v;
    }
    case Node::Kind::Neg: {
        text += "-";
        return -evaluate(*n.left, rng, terms, text);
    }
    default: break;
    }
    const bool paren = n.kind == Node::Kind::Mul || n.kind == Node::Kind::Div;
    auto side = [&](const Node& child) {
        const bool wrap = paren && (child.kind == Node::Kind::Add || child.kind == Node::Kind::Sub);
        if (wrap) text += "(";
        const int v = evaluate(child, rng, terms, text);
        if (wrap) text += ")";
        return v;
    };
    const int l = side(*n.left);
    text += n.kind == Node::Kind::Add   ? " + "
            : n.kind == Node::Kind::Sub ? " - "
            : n.kind == Node::Kind::Mul ? " * "
                                        : " / ";
    const int r = side(*n.right);
    switch (n.kind) {
    case Node::Kind::Add: return l + r;
    case Node::Kind::Sub: return l - r;
    case Node::Kind::Mul: return l * r;
    case Node::Kind::Div: return r == 0 ? 0 : static_cast<int>(std::floor(static_cast<double>(l) / r));
    default: return 0;
    }
}

// ---- Exact distributions ---------------------------------------------------------------------------

using Dist = std::map<int, double>;
constexpr std::size_t kMaxStates = 2000000;

std::optional<Dist> combine(const Dist& a, const Dist& b, Node::Kind kind) {
    if (a.size() * b.size() > kMaxStates) return std::nullopt;
    Dist out;
    for (const auto& [x, px] : a)
        for (const auto& [y, py] : b) {
            int v = 0;
            switch (kind) {
            case Node::Kind::Add: v = x + y; break;
            case Node::Kind::Sub: v = x - y; break;
            case Node::Kind::Mul: v = x * y; break;
            case Node::Kind::Div: v = y == 0 ? 0 : static_cast<int>(std::floor(static_cast<double>(x) / y)); break;
            default: return std::nullopt;
            }
            out[v] += px * py;
        }
    return out;
}

Dist singleDie(const Node& n) {
    Dist d;
    const int faces = n.maxFace() - n.minFace() + 1;
    for (int v = n.minFace(); v <= n.maxFace(); ++v) d[v] = 1.0 / faces;
    return d;
}

std::optional<Dist> diceDistribution(const Node& n) {
    if (n.explode || n.reroll || n.unique) return std::nullopt; // simulated
    const Dist die = singleDie(n);
    if (n.success.cmp != Cmp::None) {
        if (n.keep != Keep::None) return std::nullopt;
        double p = 0;
        for (const auto& [v, pv] : die)
            if (n.success.test(v)) p += pv;
        Dist out; // binomial
        for (int k = 0; k <= n.count; ++k) {
            const double logC = std::lgamma(n.count + 1.0) - std::lgamma(k + 1.0) - std::lgamma(n.count - k + 1.0);
            out[k] =
                std::exp(logC + (k ? k * std::log(p) : 0.0) + (n.count - k ? (n.count - k) * std::log(1 - p) : 0.0));
        }
        return out;
    }
    if (n.keep == Keep::None) {
        Dist sum{{0, 1.0}};
        for (int i = 0; i < n.count; ++i) {
            auto next = combine(sum, die, Node::Kind::Add);
            if (!next) return std::nullopt;
            sum = std::move(*next);
        }
        return sum;
    }
    // Keep/drop: enumerate every combination when that's small enough.
    const int faces = n.maxFace() - n.minFace() + 1;
    double combos = std::pow(static_cast<double>(faces), n.count);
    if (combos > static_cast<double>(kMaxStates)) return std::nullopt;
    Dist out;
    std::vector<int> values(static_cast<std::size_t>(n.count), n.minFace());
    const double p = 1.0 / combos;
    while (true) {
        std::vector<int> sorted = values;
        std::sort(sorted.begin(), sorted.end(), std::greater<int>());
        const int k = std::clamp(n.keepCount, 0, n.count);
        int total = 0;
        for (int i = 0; i < n.count; ++i) {
            const int fromBottom = n.count - 1 - i;
            bool keep = true;
            switch (n.keep) {
            case Keep::Highest: keep = i < k; break;
            case Keep::Lowest: keep = fromBottom < k; break;
            case Keep::DropHighest: keep = i >= k; break;
            case Keep::DropLowest: keep = fromBottom >= k; break;
            default: break;
            }
            if (keep) total += sorted[static_cast<std::size_t>(i)];
        }
        out[total] += p;
        std::size_t idx = 0;
        while (idx < values.size() && ++values[idx] > n.maxFace()) values[idx++] = n.minFace();
        if (idx == values.size()) break;
    }
    return out;
}

std::optional<Dist> distributionOf(const Node& n) {
    switch (n.kind) {
    case Node::Kind::Number: return Dist{{n.number, 1.0}};
    case Node::Kind::Dice: return diceDistribution(n);
    case Node::Kind::Neg: {
        auto inner = distributionOf(*n.left);
        if (!inner) return std::nullopt;
        Dist out;
        for (const auto& [v, p] : *inner) out[-v] += p;
        return out;
    }
    default: {
        auto l = distributionOf(*n.left);
        if (!l) return std::nullopt;
        auto r = distributionOf(*n.right);
        if (!r) return std::nullopt;
        return combine(*l, *r, n.kind);
    }
    }
}

bool isD20(const DiceTermRoll& t) { return !t.dice.empty() && t.dice.front().sides == 20 && !t.countsSuccesses; }

} // namespace

std::optional<DiceExpression> DiceExpression::parse(const std::string& text, std::string* error) {
    std::string why;
    if (trim(text).empty()) {
        if (error) *error = "enter a formula such as 2d6+3";
        return std::nullopt;
    }
    Parser parser(text);
    NodePtr root = parser.parse(why);
    if (!root) {
        if (error) *error = why;
        return std::nullopt;
    }
    DiceExpression e;
    e.text_ = trim(text);
    e.root_ = std::move(root);
    return e;
}

DiceRollResult DiceExpression::roll(Rng& rng) const {
    DiceRollResult result;
    result.expression = text_;
    std::string text;
    result.total = evaluate(*root_, rng, result.terms, text);
    result.breakdown = text + " = " + std::to_string(result.total);
    // Natural 20 / 1 on a single (possibly advantage) d20 roll.
    int d20Terms = 0;
    const DiceTermRoll* d20 = nullptr;
    for (const auto& t : result.terms)
        if (isD20(t)) {
            ++d20Terms;
            d20 = &t;
        }
    if (d20Terms == 1) {
        int kept = 0, value = 0;
        for (const auto& d : d20->dice)
            if (d.kept) ++kept, value = d.value;
        if (kept == 1) {
            result.critical = value == 20;
            result.fumble = value == 1;
        }
    }
    return result;
}

DiceDistribution DiceExpression::distribution(int simulations) const {
    DiceDistribution d;
    if (auto exact = distributionOf(*root_)) {
        d.probabilities = std::move(*exact);
        d.exact = true;
    } else {
        Rng rng(12345u); // deterministic estimate
        const int n = std::max(1000, simulations);
        for (int i = 0; i < n; ++i) {
            std::vector<DiceTermRoll> terms;
            std::string ignored;
            d.probabilities[evaluate(*root_, rng, terms, ignored)] += 1.0 / n;
        }
        d.exact = false;
    }
    // Drop vanishing tails from exact binomials etc.
    for (auto it = d.probabilities.begin(); it != d.probabilities.end();)
        it = it->second < 1e-12 ? d.probabilities.erase(it) : std::next(it);
    if (!d.probabilities.empty()) {
        d.min = d.probabilities.begin()->first;
        d.max = d.probabilities.rbegin()->first;
        for (const auto& [v, p] : d.probabilities) d.mean += v * p;
    }
    return d;
}

std::string applyAdvantage(const std::string& expression, int mode) {
    if (mode == 0) return expression;
    // Find "d20" not followed by more digits, optionally preceded by "1".
    for (std::size_t pos = expression.find("d20"); pos != std::string::npos; pos = expression.find("d20", pos + 3)) {
        const std::size_t end = pos + 3;
        if (end < expression.size() && std::isdigit(static_cast<unsigned char>(expression[end]))) continue;
        std::size_t start = pos;
        while (start > 0 && std::isdigit(static_cast<unsigned char>(expression[start - 1]))) --start;
        const std::string count = expression.substr(start, pos - start);
        if (!count.empty() && count != "1") continue; // only single d20s
        // Already has keep/drop modifiers? Leave it alone.
        if (end < expression.size() && (expression[end] == 'k' || expression[end] == 'd')) continue;
        return expression.substr(0, start) + (mode > 0 ? "2d20kh1" : "2d20kl1") + expression.substr(end);
    }
    return expression;
}

// ---- Table rolls -------------------------------------------------------------------------------

namespace {
std::vector<std::string> cellsOf(const std::string& line) {
    std::vector<std::string> cells;
    std::string t = trim(line);
    if (!t.empty() && t.front() == '|') t.erase(0, 1);
    if (!t.empty() && t.back() == '|') t.pop_back();
    std::string cell;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|') {
            cell += '|';
            ++i;
        } else if (t[i] == '|') {
            cells.push_back(trim(cell));
            cell.clear();
        } else {
            cell += t[i];
        }
    }
    cells.push_back(trim(cell));
    return cells;
}

bool isSeparatorRow(const std::string& line) {
    const std::string t = trim(line);
    return !t.empty() && t[0] == '|' && t.find_first_not_of("|-: \t") == std::string::npos &&
           t.find('-') != std::string::npos;
}

// "1-4", "5", "06–10", "00" -> [lo, hi]
bool parseRange(std::string text, int sides, int& lo, int& hi) {
    // Normalise an en dash to '-'.
    for (std::size_t p; (p = text.find("\xE2\x80\x93")) != std::string::npos;) text.replace(p, 3, "-");
    text = trim(text);
    const auto dash = text.find('-');
    auto toInt = [&](const std::string& s, int& out) {
        const std::string t = trim(s);
        if (t.empty() ||
            !std::all_of(t.begin(), t.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); }))
            return false;
        out = std::stoi(t);
        if (out == 0 && sides == 100) out = 100; // "00" on a d100
        return true;
    };
    if (dash == std::string::npos) {
        if (!toInt(text, lo)) return false;
        hi = lo;
        return true;
    }
    return toInt(text.substr(0, dash), lo) && toInt(text.substr(dash + 1), hi);
}
} // namespace

std::optional<TableRoll> rollOnTable(const std::string& markdown, const std::string& heading, Rng& rng) {
    std::vector<std::string> lines;
    {
        std::istringstream in(markdown);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
    }
    std::size_t begin = 0, end = lines.size();
    if (!trim(heading).empty()) {
        bool found = false;
        int level = 0;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const std::string t = trim(lines[i]);
            const auto hashes = t.find_first_not_of('#');
            if (hashes == 0 || hashes == std::string::npos || t[hashes] != ' ') continue;
            if (!found && equalsIgnoreCase(trim(t.substr(hashes)), trim(heading))) {
                found = true;
                level = static_cast<int>(hashes);
                begin = i + 1;
            } else if (found && static_cast<int>(hashes) <= level) {
                end = i;
                break;
            }
        }
        if (!found) return std::nullopt;
    }

    // First table in range.
    for (std::size_t i = begin; i + 1 < end; ++i) {
        if (trim(lines[i]).rfind('|', 0) != 0 || !isSeparatorRow(lines[i + 1])) continue;
        const auto header = cellsOf(lines[i]);
        std::vector<std::vector<std::string>> rows;
        for (std::size_t j = i + 2; j < end && trim(lines[j]).rfind('|', 0) == 0; ++j)
            rows.push_back(cellsOf(lines[j]));
        if (rows.empty()) return std::nullopt;
        auto rest = [](const std::vector<std::string>& cells, std::size_t from) {
            std::string out;
            for (std::size_t c = from; c < cells.size(); ++c)
                if (!cells[c].empty()) out += (out.empty() ? "" : " | ") + cells[c];
            return out;
        };
        // Die column ("d8", "1d100")?
        std::string first = toLower(header.empty() ? "" : header[0]);
        if (!first.empty() && first[0] == '1') first.erase(0, 1);
        if (first.size() > 1 && first[0] == 'd' && std::all_of(first.begin() + 1, first.end(), [](char c) {
                return std::isdigit(static_cast<unsigned char>(c));
            })) {
            const int sides = std::stoi(first.substr(1));
            const int roll = rng.uniform(1, std::max(1, sides));
            for (const auto& row : rows) {
                int lo = 0, hi = 0;
                if (!row.empty() && parseRange(row[0], sides, lo, hi) && roll >= lo && roll <= hi)
                    return TableRoll{rest(row, 1), roll, "d" + std::to_string(sides), static_cast<int>(rows.size())};
            }
            return TableRoll{"(no row for " + std::to_string(roll) + ")", roll, "d" + std::to_string(sides),
                             static_cast<int>(rows.size())};
        }
        const int pick = rng.uniform(1, static_cast<int>(rows.size()));
        return TableRoll{rest(rows[static_cast<std::size_t>(pick - 1)], 0), pick, "row", static_cast<int>(rows.size())};
    }

    // Otherwise the first list.
    std::vector<std::string> items;
    for (std::size_t i = begin; i < end; ++i) {
        const std::string t = trim(lines[i]);
        if (t.size() > 2 && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ')
            items.push_back(trim(t.substr(2)));
        else if (!items.empty() && !t.empty())
            break; // list ended
        else {
            std::size_t d = 0;
            while (d < t.size() && std::isdigit(static_cast<unsigned char>(t[d]))) ++d;
            if (d > 0 && d + 1 < t.size() && t[d] == '.' && t[d + 1] == ' ') items.push_back(trim(t.substr(d + 2)));
        }
    }
    items.erase(std::remove_if(items.begin(), items.end(), [](const std::string& s) { return s.empty(); }),
                items.end());
    if (items.empty()) return std::nullopt;
    const int pick = rng.uniform(1, static_cast<int>(items.size()));
    return TableRoll{items[static_cast<std::size_t>(pick - 1)], pick, "row", static_cast<int>(items.size())};
}

} // namespace dnd
