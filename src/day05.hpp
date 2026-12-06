#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace day05 {

using Value = std::uint64_t;

// ---- Bounded arithmetic ----
// Every operation takes an upper `limit` and yields std::nullopt when the exact result would exceed it.
// The comparison is made before adding or multiplying, so nothing can wrap around, even for huge
// operands. Part 1 has no display limit (noLimit: an empty result means the true value does not fit
// in 64 bits); Part 2 uses the four-digit display limit.

inline constexpr Value noLimit = std::numeric_limits<Value>::max();

constexpr std::optional<Value> boundedAdd(Value lhs, Value rhs, Value limit) {
    if (rhs > limit || lhs > limit - rhs) {
        return std::nullopt;
    }
    return lhs + rhs;
}

constexpr std::optional<Value> boundedMultiply(Value lhs, Value rhs, Value limit) {
    if (rhs != 0 && lhs > limit / rhs) {
        return std::nullopt;
    }
    return lhs * rhs;
}

// ---- Individual operations (integer-only digit manipulation) ----

// [A]: appends the decimal digits of A; a displayed 0 is replaced by A.
constexpr std::optional<Value> append(Value value, Value operand, Value limit = noLimit) {
    if (value == 0) {
        return operand <= limit ? std::optional<Value>(operand) : std::nullopt;
    }
    // The result is at least `shift` (value >= 1), so a shift beyond the limit already rejects it.
    Value shift = 10;
    for (Value rest = operand / 10; rest != 0; rest /= 10) {
        if (shift > limit / 10) {
            return std::nullopt;
        }
        shift *= 10;
    }
    const std::optional<Value> shifted = boundedMultiply(value, shift, limit);
    return shifted ? boundedAdd(*shifted, operand, limit) : std::nullopt;
}

// [A->B]: replaces every decimal digit A by B. The displayed 0 is the single digit "0";
// leading zeros produced by the replacement simply vanish from the resulting integer.
// Partial sums only grow, so the first one beyond the limit rejects the result.
constexpr std::optional<Value> replaceDigit(Value value, unsigned from, unsigned to, Value limit = noLimit) {
    Value result = 0;
    Value place = 1;
    while (true) {
        const auto digit = static_cast<unsigned>(value % 10);
        value /= 10;
        const std::optional<Value> term = boundedMultiply(digit == from ? to : digit, place, limit);
        const std::optional<Value> sum = term ? boundedAdd(result, *term, limit) : std::nullopt;
        if (!sum) {
            return std::nullopt;
        }
        result = *sum;
        if (value == 0) {
            return result;
        }
        place *= 10; // another digit follows, so place <= original value: no overflow
    }
}

// [oct]: writes the value in base 8 and reads those digits back as a decimal integer.
// The leading octal digit is non-zero, so the result is at least the highest place value.
constexpr std::optional<Value> octalAsDecimal(Value value, Value limit = noLimit) {
    Value result = 0;
    Value place = 1;
    while (value != 0) {
        const std::optional<Value> term = boundedMultiply(value % 8, place, limit);
        const std::optional<Value> sum = term ? boundedAdd(result, *term, limit) : std::nullopt;
        if (!sum) {
            return std::nullopt;
        }
        result = *sum;
        value /= 8;
        if (value != 0) {
            if (place > limit / 10) {
                return std::nullopt;
            }
            place *= 10;
        }
    }
    return result;
}

// [bksp]: drops the rightmost decimal digit; a single digit becomes 0.
constexpr Value backspace(Value value) {
    return value / 10;
}

// ---- Buttons ----

enum class Operation { Append, Multiply, Divide, Replace, Octal, Backspace };

// Plain value type: `operand` is A (append / multiply / divide / replacement source digit),
// `replacement` is B (replacement target digit). Unused fields stay 0.
struct Button {
    Operation operation;
    Value operand = 0;
    Value replacement = 0;

    friend constexpr bool operator==(const Button&, const Button&) = default;
};

// Result of pressing `button`, or std::nullopt when it would exceed `limit` (requires value <= limit).
constexpr std::optional<Value> tryPress(const Button& button, Value value, Value limit) {
    switch (button.operation) {
    case Operation::Append:
        return append(value, button.operand, limit);
    case Operation::Multiply:
        return boundedMultiply(value, button.operand, limit);
    case Operation::Divide:
        return value / button.operand; // the parser rejects a zero divisor; the value never grows
    case Operation::Replace:
        return replaceDigit(value, static_cast<unsigned>(button.operand),
                            static_cast<unsigned>(button.replacement), limit);
    case Operation::Octal:
        return octalAsDecimal(value, limit);
    case Operation::Backspace:
        return backspace(value);
    }
    throw std::logic_error("unknown button operation");
}

// Part 1 semantics: no display limit; a result that does not fit in 64 bits is an error.
constexpr Value press(const Button& button, Value value) {
    const std::optional<Value> next = tryPress(button, value, noLimit);
    if (!next) {
        throw std::overflow_error("displayed value overflows a 64-bit unsigned integer");
    }
    return *next;
}

// ---- Parsing ----

// Non-negative decimal number without sign or redundant leading zeros, fitting in Value.
constexpr Value parseNumber(std::string_view text, std::string_view token) {
    if (text.empty() || (text.size() > 1 && text.front() == '0')) {
        throw std::invalid_argument("invalid numeric operand in button \"" + std::string(token) + "\"");
    }
    Value number = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            throw std::invalid_argument("invalid numeric operand in button \"" + std::string(token) + "\"");
        }
        if (number > (std::numeric_limits<Value>::max() - static_cast<Value>(c - '0')) / 10) {
            throw std::invalid_argument("operand out of range in button \"" + std::string(token) + "\"");
        }
        number = number * 10 + static_cast<Value>(c - '0');
    }
    return number;
}

constexpr bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

// One bracketed token: "[A]", "[*A]", "[/A]", "[A->B]" (single digits), "[oct]" or "[bksp]".
constexpr Button parseButton(std::string_view token) {
    if (token.size() < 3 || token.front() != '[' || token.back() != ']') {
        throw std::invalid_argument("malformed button \"" + std::string(token) + "\"");
    }
    const std::string_view body = token.substr(1, token.size() - 2);
    if (body.find_first_of("[]") != std::string_view::npos) {
        throw std::invalid_argument("malformed button \"" + std::string(token) + "\"");
    }

    if (body == "oct") {
        return {Operation::Octal};
    }
    if (body == "bksp") {
        return {Operation::Backspace};
    }
    if (body.front() == '*') {
        return {Operation::Multiply, parseNumber(body.substr(1), token)};
    }
    if (body.front() == '/') {
        const Value divisor = parseNumber(body.substr(1), token);
        if (divisor == 0) {
            throw std::invalid_argument("division by zero in button \"" + std::string(token) + "\"");
        }
        return {Operation::Divide, divisor};
    }
    if (const std::size_t arrow = body.find("->"); arrow != std::string_view::npos) {
        if (body.size() != 4 || arrow != 1 || !isDigit(body[0]) || !isDigit(body[3])) {
            throw std::invalid_argument("replacement operands must be single digits in button \"" +
                                        std::string(token) + "\"");
        }
        return {Operation::Replace, static_cast<Value>(body[0] - '0'), static_cast<Value>(body[3] - '0')};
    }
    return {Operation::Append, parseNumber(body, token)};
}

// Whitespace-separated buttons, possibly spread over several lines.
inline std::vector<Button> parseButtons(std::istream& input) {
    std::vector<Button> buttons;
    std::string token;
    while (input >> token) {
        buttons.push_back(parseButton(token));
    }
    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    if (buttons.empty()) {
        throw std::invalid_argument("input contains no buttons");
    }
    return buttons;
}

// ---- State exploration ----

inline constexpr std::size_t part1MaxPresses = 3;
inline constexpr Value part2DisplayLimit = 9999;
inline constexpr std::size_t unlimitedPresses = std::numeric_limits<std::size_t>::max();

struct Exploration {
    std::vector<Value> states;                  // distinct reachable values, grouped by first depth
    std::vector<std::size_t> newStatesPerDepth; // index d: values first reached with exactly d presses
};

namespace detail {

// Breadth-first search over displayed values, shared by both parts. A value's future depends only on
// the value itself, so expanding it again at a greater depth could only reach a subset of what its
// first (minimal-depth) visit already reaches; `markNew` (true the first time a value is seen) makes
// every value enter the queue, and be expanded, at most once. The search stops after `maxPresses`
// levels or as soon as a level discovers nothing new (trailing empty levels are not recorded).
//
// A transition beyond `limit` is rejected. With a display limit it leaves the display unchanged, a
// self-loop that can never discover anything; with noLimit it means a 64-bit overflow and throws.
template <typename MarkNew>
Exploration breadthFirstSearch(const std::vector<Button>& buttons, std::size_t maxPresses, Value limit,
                               MarkNew markNew, std::size_t expectedStates = 1) {
    Exploration result;
    result.states.reserve(expectedStates);
    markNew(Value{0});
    result.states.push_back(0);
    result.newStatesPerDepth.push_back(1);

    // The queue is `states` itself: the current level is the slice [frontierBegin, frontierEnd).
    std::size_t frontierBegin = 0;
    for (std::size_t depth = 1; depth <= maxPresses && frontierBegin < result.states.size(); ++depth) {
        const std::size_t frontierEnd = result.states.size();
        for (std::size_t i = frontierBegin; i < frontierEnd; ++i) {
            const Value current = result.states[i];
            for (const Button& button : buttons) {
                const std::optional<Value> next = tryPress(button, current, limit);
                if (!next) {
                    if (limit == noLimit) {
                        throw std::overflow_error("displayed value overflows a 64-bit unsigned integer");
                    }
                    continue; // display unchanged
                }
                if (markNew(*next)) {
                    result.states.push_back(*next);
                }
            }
        }
        if (result.states.size() > frontierEnd) {
            result.newStatesPerDepth.push_back(result.states.size() - frontierEnd);
        }
        frontierBegin = frontierEnd;
    }
    return result;
}

} // namespace detail

// Part 1: unbounded values, so visited values are kept in a hash set.
inline Exploration explore(const std::vector<Button>& buttons, std::size_t maxPresses) {
    std::unordered_set<Value> seen;
    return detail::breadthFirstSearch(buttons, maxPresses, noLimit,
                                      [&seen](Value value) { return seen.insert(value).second; });
}

// Part 2: unlimited presses on a display showing 0..displayLimit (displayLimit <= 9999; smaller limits
// exist for testing). At most displayLimit + 1 states, so a fixed bitset indexed by value replaces the
// hash set and the queue is allocated once.
inline Exploration exploreDisplay(const std::vector<Button>& buttons, Value displayLimit = part2DisplayLimit) {
    if (displayLimit > part2DisplayLimit) {
        throw std::invalid_argument("display limit must not exceed 9999");
    }
    std::bitset<part2DisplayLimit + 1> seen;
    const auto markNew = [&seen](Value value) {
        const auto index = static_cast<std::size_t>(value);
        if (seen.test(index)) {
            return false;
        }
        seen.set(index);
        return true;
    };
    return detail::breadthFirstSearch(buttons, unlimitedPresses, displayLimit, markNew,
                                      static_cast<std::size_t>(displayLimit) + 1);
}

inline Value sumOfStates(const std::vector<Value>& states) {
    Value total = 0;
    for (const Value state : states) {
        const std::optional<Value> sum = boundedAdd(total, state, noLimit);
        if (!sum) {
            throw std::overflow_error("sum of reachable values overflows a 64-bit unsigned integer");
        }
        total = *sum;
    }
    return total;
}

// Part 1: sum of all distinct values reachable from 0 with at most `maxPresses` presses (0 included).
inline Value sumReachable(const std::vector<Button>& buttons, std::size_t maxPresses) {
    return sumOfStates(explore(buttons, maxPresses).states);
}

// Part 2: sum of all distinct values reachable from 0 with any number of presses (0 included).
inline Value sumReachableOnDisplay(const std::vector<Button>& buttons, Value displayLimit = part2DisplayLimit) {
    return sumOfStates(exploreDisplay(buttons, displayLimit).states);
}

} // namespace day05
