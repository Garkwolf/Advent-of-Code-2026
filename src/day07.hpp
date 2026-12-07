#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <iterator>
#include <limits>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace day07 {

// ---- Exact coordinates ----

// numerator / 2^exponent, normalized (exponent == 0 or numerator odd), so equal values compare equal.
// Offsets and midpoints only ever add integers and halve sums, so every location is such a dyadic
// rational; nothing is rounded. Every operation throws std::overflow_error instead of wrapping.
class Dyadic {
public:
    static constexpr int maxExponent = 62;

    constexpr Dyadic(std::int64_t integer = 0) : numerator_(integer) {}

    static constexpr Dyadic fromParts(std::int64_t numerator, int exponent) {
        if (exponent < 0 || exponent > maxExponent) {
            throw std::overflow_error("coordinate precision exceeds 2^-62");
        }
        while (exponent > 0 && numerator % 2 == 0) {
            numerator /= 2;
            --exponent;
        }
        Dyadic result(numerator);
        result.exponent_ = exponent;
        return result;
    }

    constexpr std::int64_t numerator() const { return numerator_; }
    constexpr int exponent() const { return exponent_; }
    constexpr bool isInteger() const { return exponent_ == 0; }

    friend constexpr bool operator==(const Dyadic&, const Dyadic&) = default;

    friend constexpr Dyadic operator+(const Dyadic& a, const Dyadic& b) {
        const int exponent = a.exponent_ > b.exponent_ ? a.exponent_ : b.exponent_;
        return fromParts(checkedAdd(scaled(a.numerator_, exponent - a.exponent_),
                                    scaled(b.numerator_, exponent - b.exponent_)),
                         exponent);
    }

    // (a + b) / 2; the sum's numerator must fit in 64 bits.
    friend constexpr Dyadic midpoint(const Dyadic& a, const Dyadic& b) {
        const Dyadic sum = a + b;
        return fromParts(sum.numerator_, sum.exponent_ + 1);
    }

private:
    static constexpr std::int64_t checkedAdd(std::int64_t a, std::int64_t b) {
        if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
            (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b)) {
            throw std::overflow_error("coordinate overflows a 64-bit integer");
        }
        return a + b;
    }

    // value * 2^shift
    static constexpr std::int64_t scaled(std::int64_t value, int shift) {
        const std::int64_t factor = std::int64_t{1} << shift; // shift <= maxExponent
        if (value > std::numeric_limits<std::int64_t>::max() / factor ||
            value < std::numeric_limits<std::int64_t>::min() / factor) {
            throw std::overflow_error("coordinate overflows a 64-bit integer");
        }
        return value * factor;
    }

    std::int64_t numerator_ = 0;
    int exponent_ = 0;
};

// Integers print as such; other values as an exact fraction, e.g. "-3/4".
inline std::ostream& operator<<(std::ostream& out, const Dyadic& value) {
    out << value.numerator();
    if (!value.isInteger()) {
        out << '/' << (std::uint64_t{1} << value.exponent());
    }
    return out;
}

// A position with exact coordinates: Dyadic for Part 1, Rational for Part 2.
template <typename Coordinate>
struct BasicPoint {
    Coordinate x;
    Coordinate y;

    friend constexpr bool operator==(const BasicPoint&, const BasicPoint&) = default;
};

template <typename Coordinate>
std::ostream& operator<<(std::ostream& out, const BasicPoint<Coordinate>& point) {
    return out << point.x << ',' << point.y;
}

using Point = BasicPoint<Dyadic>;

// ---- Document representation ----

using LocationId = std::uint32_t;

enum class Kind : std::uint8_t {
    Absolute, // location is at (dx, dy)
    Offset,   // location = first + (dx, dy)
    Midpoint, // location = (first + second) / 2
};

struct Instruction {
    Kind kind = Kind::Absolute;
    LocationId location = 0;
    LocationId first = 0;  // Offset, Midpoint
    LocationId second = 0; // Midpoint
    std::int64_t dx = 0;
    std::int64_t dy = 0;
    std::size_t line = 0; // 1-based input line, for messages

    // Locations this instruction depends on (0, 1 or 2; a midpoint of a location with itself has 1).
    std::size_t dependencyCount() const {
        return kind == Kind::Absolute ? 0 : kind == Kind::Offset || first == second ? 1 : 2;
    }
};

struct TransparentStringHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view text) const { return std::hash<std::string_view>{}(text); }
};

// Every parsed instruction, in input order; several instructions may define the same location.
// Names (defined or only referenced) get compact ids in order of first appearance.
struct Document {
    std::vector<Instruction> instructions;
    std::vector<std::string> names;
    std::unordered_map<std::string, LocationId, TransparentStringHash, std::equal_to<>> ids;

    std::optional<LocationId> find(std::string_view name) const {
        const auto entry = ids.find(name);
        return entry == ids.end() ? std::nullopt : std::optional<LocationId>(entry->second);
    }

    LocationId intern(std::string_view name) {
        if (const auto entry = ids.find(name); entry != ids.end()) {
            return entry->second;
        }
        const auto id = static_cast<LocationId>(names.size());
        names.emplace_back(name);
        ids.emplace(names.back(), id);
        return id;
    }
};

// ---- Parsing ----

namespace detail {

[[noreturn]] inline void fail(std::size_t lineNumber, const std::string& message) {
    throw std::invalid_argument("line " + std::to_string(lineNumber) + ": " + message);
}

inline bool isName(std::string_view text) {
    if (text.empty()) {
        return false;
    }
    for (const char c : text) {
        if (c < 'A' || c > 'Z') {
            return false;
        }
    }
    return true;
}

// Optional '+' or '-', then at least one decimal digit; "-0" is zero.
inline std::int64_t parseInteger(std::string_view text, std::size_t lineNumber) {
    const bool hasSign = !text.empty() && (text.front() == '+' || text.front() == '-');
    const std::string_view digits = hasSign ? text.substr(1) : text;
    const bool allDigits = !digits.empty() && digits.find_first_not_of("0123456789") == std::string_view::npos;
    // from_chars accepts '-' but not '+'; parsing "-digits" as a whole keeps INT64_MIN representable.
    const std::string_view number = !text.empty() && text.front() == '+' ? digits : text;
    std::int64_t value = 0;
    const char* const last = number.data() + number.size();
    const auto [end, error] = std::from_chars(number.data(), last, value);
    if (!allDigits || error != std::errc{} || end != last) {
        fail(lineNumber, "invalid number \"" + std::string(text) + "\"");
    }
    return value;
}

// "x,y" with signed components.
inline std::pair<std::int64_t, std::int64_t> parsePair(std::string_view text, std::size_t lineNumber) {
    const std::size_t comma = text.find(',');
    if (comma == std::string_view::npos) {
        fail(lineNumber, "expected \"x,y\" but got \"" + std::string(text) + "\"");
    }
    return {parseInteger(text.substr(0, comma), lineNumber), parseInteger(text.substr(comma + 1), lineNumber)};
}

} // namespace detail

// One instruction per line, words separated by single spaces:
//   NAME is at X,Y            NAME is DX,DY from BASE            NAME is between FIRST and SECOND
// Names are uppercase letters A-Z; numbers are signed 64-bit integers with an optional '+' sign.
// Blank lines and a trailing '\r' are ignored.
inline Document parseDocument(std::istream& input) {
    Document document;
    std::string line;
    std::size_t lineNumber = 0;

    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }

        std::string_view words[7];
        std::size_t count = 0;
        for (std::string_view rest = line;;) {
            const std::size_t space = rest.find(' ');
            if (count == std::size(words)) {
                detail::fail(lineNumber, "too many words");
            }
            words[count++] = rest.substr(0, space);
            if (space == std::string_view::npos) {
                break;
            }
            rest.remove_prefix(space + 1);
        }

        const auto nameAt = [&](std::size_t index) {
            if (!detail::isName(words[index])) {
                detail::fail(lineNumber, "invalid location name \"" + std::string(words[index]) + "\"");
            }
            return document.intern(words[index]);
        };

        Instruction instruction;
        instruction.line = lineNumber;
        if (count == 4 && words[1] == "is" && words[2] == "at") {
            instruction.kind = Kind::Absolute;
            std::tie(instruction.dx, instruction.dy) = detail::parsePair(words[3], lineNumber);
            instruction.location = nameAt(0);
        } else if (count == 5 && words[1] == "is" && words[3] == "from") {
            instruction.kind = Kind::Offset;
            std::tie(instruction.dx, instruction.dy) = detail::parsePair(words[2], lineNumber);
            instruction.location = nameAt(0);
            instruction.first = nameAt(4);
        } else if (count == 6 && words[1] == "is" && words[2] == "between" && words[4] == "and") {
            instruction.kind = Kind::Midpoint;
            instruction.location = nameAt(0);
            instruction.first = nameAt(3);
            instruction.second = nameAt(5);
        } else {
            detail::fail(lineNumber, "unrecognized instruction \"" + line + "\"");
        }
        document.instructions.push_back(instruction);
    }

    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    if (document.instructions.empty()) {
        throw std::invalid_argument("input contains no instructions");
    }
    return document;
}

// ---- Solving ----

// Every location the target depends on, through any of its definitions, gets its position by event-driven
// forward propagation: an instruction fires once all of its dependencies are known (absolute instructions
// immediately). The first instruction to fire for a location determines it; every later one that fires
// must agree.
//
// Contract: only the target's dependency closure is evaluated, so undefined names, cycles or conflicts
// elsewhere are irrelevant. Inside the closure, two evaluable instructions that disagree are an error
// (std::invalid_argument), and so is an intermediate value outside the exact 64-bit dyadic domain
// (std::overflow_error). Locations that cannot be evaluated (undefined dependencies, cycles without an
// anchor) simply stay unknown. Result: the position of every determined location in the closure.
inline std::vector<std::optional<Point>> resolveDependencies(const Document& document, LocationId target) {
    const std::size_t locations = document.names.size();
    const std::vector<Instruction>& instructions = document.instructions;

    // Definitions of each location, and the instructions using each location (once per instruction).
    std::vector<std::vector<std::uint32_t>> definitions(locations);
    std::vector<std::vector<std::uint32_t>> users(locations);
    for (std::uint32_t i = 0; i < instructions.size(); ++i) {
        const Instruction& instruction = instructions[i];
        definitions[instruction.location].push_back(i);
        if (instruction.kind != Kind::Absolute) {
            users[instruction.first].push_back(i);
        }
        if (instruction.kind == Kind::Midpoint && instruction.second != instruction.first) {
            users[instruction.second].push_back(i);
        }
    }

    // Dependency closure of the target.
    std::vector<bool> inClosure(locations, false);
    std::vector<LocationId> stack;
    const auto visit = [&](LocationId location) {
        if (!inClosure[location]) {
            inClosure[location] = true;
            stack.push_back(location);
        }
    };
    visit(target);
    while (!stack.empty()) {
        const LocationId location = stack.back();
        stack.pop_back();
        for (const std::uint32_t i : definitions[location]) {
            const Instruction& instruction = instructions[i];
            if (instruction.kind != Kind::Absolute) {
                visit(instruction.first);
            }
            if (instruction.kind == Kind::Midpoint) {
                visit(instruction.second);
            }
        }
    }

    // Event-driven propagation inside the closure.
    std::vector<std::optional<Point>> position(locations);
    std::vector<std::uint32_t> determinedBy(locations, 0);
    std::vector<std::uint8_t> pending(instructions.size(), 0);
    std::vector<std::uint32_t> ready;
    for (std::uint32_t i = 0; i < instructions.size(); ++i) {
        if (inClosure[instructions[i].location]) {
            pending[i] = static_cast<std::uint8_t>(instructions[i].dependencyCount());
            if (pending[i] == 0) {
                ready.push_back(i);
            }
        }
    }
    while (!ready.empty()) {
        const std::uint32_t i = ready.back();
        ready.pop_back();
        const Instruction& instruction = instructions[i];
        Point value;
        switch (instruction.kind) {
        case Kind::Absolute:
            value = {instruction.dx, instruction.dy};
            break;
        case Kind::Offset: {
            const Point& base = *position[instruction.first];
            value = {base.x + instruction.dx, base.y + instruction.dy};
            break;
        }
        case Kind::Midpoint: {
            const Point& a = *position[instruction.first];
            const Point& b = *position[instruction.second];
            value = {midpoint(a.x, b.x), midpoint(a.y, b.y)};
            break;
        }
        }

        std::optional<Point>& known = position[instruction.location];
        if (known) {
            if (*known != value) {
                const std::size_t earlierLine = instructions[determinedBy[instruction.location]].line;
                throw std::invalid_argument("line " + std::to_string(instruction.line) +
                                            ": conflicting position for " + document.names[instruction.location] +
                                            " (line " + std::to_string(earlierLine) + " already determined it)");
            }
            continue;
        }
        known = value;
        determinedBy[instruction.location] = i;
        for (const std::uint32_t user : users[instruction.location]) {
            if (inClosure[instructions[user].location] && --pending[user] == 0) {
                ready.push_back(user);
            }
        }
    }
    return position;
}

// Position of the location called `target`.
inline Point locate(const Document& document, std::string_view target) {
    const std::optional<LocationId> id = document.find(target);
    if (!id) {
        throw std::invalid_argument("location " + std::string(target) + " does not appear in the input");
    }
    const std::optional<Point> position = resolveDependencies(document, *id)[*id];
    if (!position) {
        throw std::invalid_argument("the position of " + std::string(target) + " cannot be determined");
    }
    return *position;
}

// ---- Part 2: every instruction as an exact linear constraint ----
//
//   A is at x,y            A = (x, y)
//   B is dx,dy from A      B - A = (dx, dy)
//   C is between A and B   2C - A - B = 0
//
// Both axes share the coefficients, so one elimination handles x and y together.

namespace detail {

// |value| without overflow, including INT64_MIN.
constexpr std::uint64_t magnitude(std::int64_t value) {
    return value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
}

constexpr std::uint64_t gcd(std::uint64_t a, std::uint64_t b) {
    while (b != 0) {
        a %= b;
        std::swap(a, b);
    }
    return a;
}

// Sign and magnitude back to int64; the magnitude must fit (<= 2^63 if negative, < 2^63 otherwise).
constexpr std::int64_t withSign(bool negative, std::uint64_t value) {
    return static_cast<std::int64_t>(negative ? std::uint64_t{0} - value : value); // modular conversion (C++20)
}

[[noreturn]] inline void eliminationOverflow() {
    throw std::overflow_error("linear elimination exceeds the 64-bit integer range");
}

// p·a - q·b, computed in sign-magnitude form: exact whenever both products are below 2^64 in magnitude and
// the result fits in int64 (so e.g. 0 - (-1)·INT64_MIN = INT64_MIN works); otherwise std::overflow_error.
// `peak` records the largest product or result magnitude.
inline std::int64_t combine(std::int64_t p, std::int64_t a, std::int64_t q, std::int64_t b, std::uint64_t& peak) {
    const auto product = [](std::int64_t x, std::int64_t y) {
        const std::uint64_t mx = magnitude(x);
        const std::uint64_t my = magnitude(y);
        if (mx != 0 && my > std::numeric_limits<std::uint64_t>::max() / mx) {
            eliminationOverflow();
        }
        return std::pair{(x < 0) != (y < 0), mx * my};
    };
    const auto [firstNegative, first] = product(p, a);
    const auto [secondNegative, second] = product(q, b); // subtracted: -q·b is negative iff q·b is not
    bool negative = firstNegative;
    std::uint64_t result = 0;
    if (firstNegative == !secondNegative) {
        if (first > std::numeric_limits<std::uint64_t>::max() - second) {
            eliminationOverflow();
        }
        result = first + second;
    } else if (first >= second) {
        result = first - second;
    } else {
        result = second - first;
        negative = !secondNegative;
    }
    if (result > (std::uint64_t{1} << 63) - (negative ? 0 : 1)) {
        eliminationOverflow();
    }
    peak = std::max({peak, first, second, result});
    return withSign(negative, result);
}

inline std::int64_t checkedNegate(std::int64_t value) {
    if (value == std::numeric_limits<std::int64_t>::min()) {
        eliminationOverflow();
    }
    return -value;
}

// value / divisor for a divisor of |value| (divisor >= 1).
constexpr std::int64_t divideExact(std::int64_t value, std::uint64_t divisor) {
    return withSign(value < 0, magnitude(value) / divisor);
}

} // namespace detail

// numerator / denominator in lowest terms, denominator > 0.
struct Rational {
    std::int64_t numerator = 0;
    std::int64_t denominator = 1;

    // Requires denominator > 0.
    static constexpr Rational of(std::int64_t numerator, std::int64_t denominator) {
        const std::uint64_t g = detail::gcd(detail::magnitude(numerator), detail::magnitude(denominator));
        return {detail::divideExact(numerator, g), detail::divideExact(denominator, g)};
    }

    friend constexpr bool operator==(const Rational&, const Rational&) = default;
};

inline std::ostream& operator<<(std::ostream& out, const Rational& value) {
    out << value.numerator;
    if (value.denominator != 1) {
        out << '/' << value.denominator;
    }
    return out;
}

using RationalPoint = BasicPoint<Rational>;

struct ConstraintStatistics {
    std::size_t variables = 0;        // locations in the target's connected component
    std::size_t equations = 0;        // instructions in that component
    std::size_t rank = 0;             // independent equations
    std::size_t eliminations = 0;     // row-reduction steps
    std::size_t maxTerms = 0;         // most variables in a stored row
    std::uint64_t maxCoefficient = 0; // largest |coefficient| ever computed, before normalization
    std::uint64_t maxConstant = 0;    // largest |right-hand side| ever computed, before normalization

    std::size_t freeVariables() const { return variables - rank; }
};

struct ConstraintSolution {
    std::optional<RationalPoint> target; // empty: the constraints do not determine the target uniquely
    ConstraintStatistics statistics;
};

namespace detail {

struct Term {
    std::uint32_t column;
    std::int64_t coefficient;
};

// sum(coefficient * variable) = (x, y), terms sorted by column, no zero coefficients.
struct Row {
    std::vector<Term> terms;
    std::int64_t x = 0;
    std::int64_t y = 0;
};

inline void track(std::uint64_t& maximum, std::int64_t value) {
    maximum = std::max(maximum, magnitude(value));
}

// Divide the whole row, both right-hand sides included, by the gcd of its entries.
inline void normalize(Row& row) {
    std::uint64_t g = gcd(magnitude(row.x), magnitude(row.y));
    for (const Term& term : row.terms) {
        g = gcd(g, magnitude(term.coefficient));
    }
    if (g > 1) {
        for (Term& term : row.terms) {
            term.coefficient = divideExact(term.coefficient, g);
        }
        row.x = divideExact(row.x, g);
        row.y = divideExact(row.y, g);
    }
}

// (b/g)·row - (a/g)·pivot with a, b the leading coefficients (b > 0) and g = gcd(a, b): cancels the
// shared leading column exactly; every other column of either row is larger.
inline Row eliminate(const Row& row, const Row& pivot, ConstraintStatistics& statistics) {
    const std::int64_t a = row.terms.front().coefficient;
    const std::int64_t b = pivot.terms.front().coefficient;
    const auto g = static_cast<std::int64_t>(gcd(magnitude(a), magnitude(b))); // 1 <= g <= b
    const std::int64_t rowFactor = b / g;
    const std::int64_t pivotFactor = a / g;
    const auto combine = [&](std::int64_t mine, std::int64_t theirs, std::uint64_t& peak) {
        return detail::combine(rowFactor, mine, pivotFactor, theirs, peak);
    };

    Row result;
    result.terms.reserve(row.terms.size() + pivot.terms.size() - 2);
    auto mine = row.terms.begin() + 1;
    auto theirs = pivot.terms.begin() + 1;
    while (mine != row.terms.end() || theirs != pivot.terms.end()) {
        std::uint32_t column = 0;
        std::int64_t value = 0;
        if (theirs == pivot.terms.end() || (mine != row.terms.end() && mine->column < theirs->column)) {
            column = mine->column;
            value = combine((mine++)->coefficient, 0, statistics.maxCoefficient);
        } else if (mine == row.terms.end() || theirs->column < mine->column) {
            column = theirs->column;
            value = combine(0, (theirs++)->coefficient, statistics.maxCoefficient);
        } else {
            column = mine->column;
            value = combine((mine++)->coefficient, (theirs++)->coefficient, statistics.maxCoefficient);
        }
        if (value != 0) {
            result.terms.push_back({column, value});
        }
    }
    result.x = combine(row.x, pivot.x, statistics.maxConstant);
    result.y = combine(row.y, pivot.y, statistics.maxConstant);
    return result;
}

} // namespace detail

// Solves the constraints of the target's connected component exactly; other components cannot affect it.
//
// Columns follow a breadth-first search from the target, in reverse: the farthest locations come first and
// the target last. Rows are added one at a time and reduced to echelon form with integer-only, gcd-normalized
// elimination: while a row's leading column already has a pivot row, it is cancelled (raising the leading
// column), so every stored row only contains columns after its leading one. A row that cancels completely
// is redundant, or a contradiction if a right-hand side remains (std::invalid_argument).
//
// Because the target's column is last, the target is uniquely determined exactly when it ends up as a
// pivot column, and its row then reads a·target = (x, y): no back substitution is needed, and no value is
// ever chosen for a free variable. Otherwise the target varies with the free variables: the result is empty.
//
// Every intermediate value must fit in a signed 64-bit integer (std::overflow_error otherwise).
inline ConstraintSolution solveConstraints(const Document& document, LocationId target) {
    const std::vector<Instruction>& instructions = document.instructions;
    ConstraintSolution solution;
    ConstraintStatistics& statistics = solution.statistics;

    const auto forEachLocation = [](const Instruction& instruction, auto&& action) {
        action(instruction.location);
        if (instruction.kind != Kind::Absolute) {
            action(instruction.first);
        }
        if (instruction.kind == Kind::Midpoint) {
            action(instruction.second);
        }
    };

    // Instructions mentioning each location (repeats are harmless).
    std::vector<std::vector<std::uint32_t>> mentions(document.names.size());
    for (std::uint32_t i = 0; i < instructions.size(); ++i) {
        forEachLocation(instructions[i], [&](LocationId location) { mentions[location].push_back(i); });
    }

    // Breadth-first search over the component; column[] first holds the visiting order.
    constexpr std::uint32_t unvisited = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> column(document.names.size(), unvisited);
    std::vector<LocationId> order{target};
    column[target] = 0;
    std::vector<bool> inComponent(instructions.size(), false);
    for (std::size_t head = 0; head < order.size(); ++head) {
        for (const std::uint32_t i : mentions[order[head]]) {
            if (inComponent[i]) {
                continue;
            }
            inComponent[i] = true;
            ++statistics.equations;
            forEachLocation(instructions[i], [&](LocationId location) {
                if (column[location] == unvisited) {
                    column[location] = static_cast<std::uint32_t>(order.size());
                    order.push_back(location);
                }
            });
        }
    }
    const auto variables = static_cast<std::uint32_t>(order.size());
    for (const LocationId location : order) {
        column[location] = variables - 1 - column[location]; // the target gets the last column
    }
    statistics.variables = variables;

    std::vector<detail::Row> pivots(variables); // pivots[c]: the stored row leading with column c, if any
    for (std::uint32_t i = 0; i < instructions.size(); ++i) {
        if (!inComponent[i]) {
            continue;
        }
        const Instruction& instruction = instructions[i];
        detail::Row row;
        switch (instruction.kind) {
        case Kind::Absolute:
            row.terms = {{column[instruction.location], 1}};
            break;
        case Kind::Offset:
            row.terms = {{column[instruction.location], 1}, {column[instruction.first], -1}};
            break;
        case Kind::Midpoint:
            row.terms = {{column[instruction.location], 2}, {column[instruction.first], -1},
                         {column[instruction.second], -1}};
            break;
        }
        if (instruction.kind != Kind::Midpoint) {
            row.x = instruction.dx;
            row.y = instruction.dy;
        }
        // Sort by column and combine repeated locations (e.g. "A is between A and B" is A - B = 0).
        std::sort(row.terms.begin(), row.terms.end(),
                  [](const detail::Term& a, const detail::Term& b) { return a.column < b.column; });
        std::size_t kept = 0;
        for (const detail::Term& term : row.terms) {
            if (kept > 0 && row.terms[kept - 1].column == term.column) {
                row.terms[kept - 1].coefficient += term.coefficient; // |sum| <= 2
            } else {
                row.terms[kept++] = term;
            }
        }
        row.terms.resize(kept);
        std::erase_if(row.terms, [](const detail::Term& term) { return term.coefficient == 0; });
        detail::track(statistics.maxConstant, row.x);
        detail::track(statistics.maxConstant, row.y);
        detail::normalize(row);

        while (!row.terms.empty() && !pivots[row.terms.front().column].terms.empty()) {
            row = detail::eliminate(row, pivots[row.terms.front().column], statistics);
            detail::normalize(row);
            ++statistics.eliminations;
        }
        if (row.terms.empty()) {
            if (row.x != 0 || row.y != 0) {
                throw std::invalid_argument("line " + std::to_string(instruction.line) +
                                            ": contradicts the other constraints on " + document.names[target] +
                                            "'s component");
            }
            continue; // redundant
        }
        if (row.terms.front().coefficient < 0) {
            for (detail::Term& term : row.terms) {
                term.coefficient = detail::checkedNegate(term.coefficient);
            }
            row.x = detail::checkedNegate(row.x);
            row.y = detail::checkedNegate(row.y);
        }
        statistics.maxTerms = std::max(statistics.maxTerms, row.terms.size());
        ++statistics.rank;
        pivots[row.terms.front().column] = std::move(row);
    }
    for (const detail::Row& row : pivots) {
        for (const detail::Term& term : row.terms) {
            detail::track(statistics.maxCoefficient, term.coefficient);
        }
    }

    const detail::Row& last = pivots[variables - 1];
    if (!last.terms.empty()) {
        const std::int64_t a = last.terms.front().coefficient; // the only term, and positive
        solution.target = RationalPoint{Rational::of(last.x, a), Rational::of(last.y, a)};
    }
    return solution;
}

// Position of the location called `target`, if the constraints determine it uniquely.
inline RationalPoint locateConstrained(const Document& document, std::string_view target) {
    const std::optional<LocationId> id = document.find(target);
    if (!id) {
        throw std::invalid_argument("location " + std::string(target) + " does not appear in the input");
    }
    const ConstraintSolution solution = solveConstraints(document, *id);
    if (!solution.target) {
        throw std::invalid_argument("the position of " + std::string(target) +
                                    " is not uniquely determined by the constraints");
    }
    return *solution.target;
}

} // namespace day07
