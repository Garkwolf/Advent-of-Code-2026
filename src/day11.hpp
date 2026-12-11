#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace day11 {

// The accumulator, operands and thresholds are exact signed 64-bit integers. Every input number is
// range-checked when parsed and every result is checked before it is formed, so a program either
// produces its exact result or reports the first instruction whose result does not fit.
using Value = std::int64_t;

inline constexpr Value minValue = std::numeric_limits<Value>::min();
inline constexpr Value maxValue = std::numeric_limits<Value>::max();

// ---- Checked arithmetic ----
// Each test compares one operand against a bound that is itself in range (max - b for b > 0,
// min - b for b <= 0, ...), so no intermediate value can overflow and nothing is ever negated.

// a + b, or std::nullopt when the exact sum does not fit.
constexpr std::optional<Value> checkedAdd(Value a, Value b) {
    if (b > 0 ? a > maxValue - b : a < minValue - b) {
        return std::nullopt;
    }
    return a + b;
}

// a - b, or std::nullopt when the exact difference does not fit.
constexpr std::optional<Value> checkedSubtract(Value a, Value b) {
    if (b < 0 ? a > maxValue + b : a < minValue + b) {
        return std::nullopt;
    }
    return a - b;
}

// ---- Instructions ----

enum class Operation : std::uint8_t {
    add,          // acc = acc + X
    subtractFrom, // acc = X - acc
};

enum class Condition : std::uint8_t {
    always,  // no condition
    less,    // if acc < Y
    greater, // if acc > Y
};

// One parsed instruction: X is `operand`, Y is `threshold` (0 when the condition is `always`).
struct Instruction {
    Value operand = 0;
    Value threshold = 0;
    Operation operation = Operation::add;
    Condition condition = Condition::always;

    friend constexpr bool operator==(const Instruction&, const Instruction&) = default;
};

// Strict comparisons: an accumulator equal to the threshold satisfies neither condition.
constexpr bool conditionHolds(const Instruction& instruction, Value acc) {
    switch (instruction.condition) {
    case Condition::always:
        return true;
    case Condition::less:
        return acc < instruction.threshold;
    case Condition::greater:
        return acc > instruction.threshold;
    }
    throw std::logic_error("unknown condition");
}

// The operation alone, ignoring the condition; std::nullopt when the result does not fit.
constexpr std::optional<Value> applyOperation(const Instruction& instruction, Value acc) {
    switch (instruction.operation) {
    case Operation::add:
        return checkedAdd(acc, instruction.operand);
    case Operation::subtractFrom:
        return checkedSubtract(instruction.operand, acc);
    }
    throw std::logic_error("unknown operation");
}

// One instruction. The condition is tested on the incoming accumulator; when it is false the
// accumulator is returned unchanged and no arithmetic is attempted (so it cannot overflow).
constexpr std::optional<Value> step(const Instruction& instruction, Value acc) {
    if (!conditionHolds(instruction, acc)) {
        return acc;
    }
    return applyOperation(instruction, acc);
}

namespace detail {

[[noreturn]] inline void overflow(std::size_t instruction, Value acc) {
    throw std::overflow_error("instruction " + std::to_string(instruction) + ": the result for acc = " +
                              std::to_string(acc) + " does not fit in a signed 64-bit accumulator");
}

} // namespace detail

// Executes the program in order from `initial`. Throws std::overflow_error naming the first
// (1-based) instruction whose executed operation would leave the signed 64-bit range.
constexpr Value run(std::span<const Instruction> program, Value initial) {
    Value acc = initial;
    for (std::size_t i = 0; i < program.size(); ++i) {
        const std::optional<Value> next = step(program[i], acc);
        if (!next) {
            detail::overflow(i + 1, acc);
        }
        acc = *next;
    }
    return acc;
}

inline constexpr Value part1Initial = 2026;

constexpr Value part1(std::span<const Instruction> program) {
    return run(program, part1Initial);
}

// ---- Parsing ----
//
// Grammar (single spaces, nothing else on the line):
//   instruction := "acc = " operation [ " if acc " ("<" | ">") " " number ]
//   operation   := "acc + " number | number " - acc"
//   number      := ["-"] digits, in canonical form (no "+", no redundant leading zero, no "-0"),
//                  within [-2^63, 2^63 - 1]
// Lines are separated by LF; a CR directly before the LF (or at the end of the input) is dropped,
// so LF, CRLF and a missing final newline are all accepted. Empty lines are rejected.

namespace detail {

[[noreturn]] inline void malformed(std::size_t line, std::string_view text, std::string_view reason) {
    throw std::invalid_argument("line " + std::to_string(line) + ": " + std::string(reason) + " in \"" +
                                std::string(text) + "\"");
}

[[noreturn]] inline void outOfRange(std::size_t line, std::string_view number) {
    throw std::out_of_range("line " + std::to_string(line) + ": " + std::string(number) +
                            " does not fit in a signed 64-bit integer");
}

} // namespace detail

// A number token. The magnitude is accumulated in uint64 against the limit 2^63 (negative) or
// 2^63 - 1 (positive) before every step; a negative result is formed as min + (2^63 - magnitude).
constexpr Value parseValue(std::string_view token, std::size_t line = 1, std::string_view text = {}) {
    const bool negative = token.starts_with('-');
    const std::string_view digits = negative ? token.substr(1) : token;
    if (digits.empty()) {
        detail::malformed(line, text, "missing number");
    }
    for (const char c : digits) {
        if (c < '0' || c > '9') {
            detail::malformed(line, text, "invalid number");
        }
    }
    if ((digits.size() > 1 && digits.front() == '0') || (negative && digits == "0")) {
        detail::malformed(line, text, "non-canonical number");
    }
    constexpr std::uint64_t positiveLimit = static_cast<std::uint64_t>(maxValue);
    const std::uint64_t limit = negative ? positiveLimit + 1 : positiveLimit;
    std::uint64_t magnitude = 0;
    for (const char c : digits) {
        const auto digit = static_cast<std::uint64_t>(c - '0');
        if (magnitude > (limit - digit) / 10) {
            detail::outOfRange(line, token);
        }
        magnitude = magnitude * 10 + digit;
    }
    if (!negative) {
        return static_cast<Value>(magnitude);
    }
    return minValue + static_cast<Value>(limit - magnitude); // magnitude in [1, 2^63]
}

// One line without its line terminator; `line` (1-based) only labels error messages.
constexpr Instruction parseInstruction(std::string_view text, std::size_t line = 1) {
    std::string_view rest = text;
    const auto consume = [&rest](std::string_view prefix) {
        if (!rest.starts_with(prefix)) {
            return false;
        }
        rest.remove_prefix(prefix.size());
        return true;
    };
    const auto number = [&] {
        const std::string_view token = rest.substr(0, rest.find(' '));
        rest.remove_prefix(token.size());
        return parseValue(token, line, text);
    };

    Instruction instruction;
    if (!consume("acc = ")) {
        detail::malformed(line, text, "expected \"acc = \"");
    }
    if (consume("acc + ")) {
        instruction.operation = Operation::add;
        instruction.operand = number();
    } else {
        instruction.operation = Operation::subtractFrom;
        instruction.operand = number();
        if (!consume(" - acc")) {
            detail::malformed(line, text, "expected \"acc + X\" or \"X - acc\"");
        }
    }
    if (rest.empty()) {
        return instruction;
    }
    if (!consume(" if acc ")) {
        detail::malformed(line, text, "expected the end of the line or \" if acc < Y\" / \" if acc > Y\"");
    }
    if (consume("< ")) {
        instruction.condition = Condition::less;
    } else if (consume("> ")) {
        instruction.condition = Condition::greater;
    } else {
        detail::malformed(line, text, "expected \"<\" or \">\" followed by a space");
    }
    instruction.threshold = number();
    if (!rest.empty()) {
        detail::malformed(line, text, "unexpected text after the condition");
    }
    return instruction;
}

constexpr std::vector<Instruction> parseProgram(std::string_view input) {
    std::vector<Instruction> program;
    program.reserve(static_cast<std::size_t>(std::count(input.begin(), input.end(), '\n')) + 1);
    for (std::size_t line = 1; !input.empty(); ++line) {
        const std::size_t end = input.find('\n');
        std::string_view text = input.substr(0, end);
        input.remove_prefix(end == std::string_view::npos ? input.size() : end + 1);
        if (text.ends_with('\r')) {
            text.remove_suffix(1);
        }
        if (text.empty()) {
            detail::malformed(line, text, "empty line");
        }
        program.push_back(parseInstruction(text, line));
    }
    if (program.empty()) {
        throw std::invalid_argument("input contains no instructions");
    }
    return program;
}

inline std::vector<Instruction> parseProgram(std::istream& input) {
    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    return parseProgram(std::string_view(text));
}

// ---- Part 2: every initial accumulator that produces a target ----
//
// The program is run backwards on sets of accumulator values. A set is a normalized interval list:
// non-empty inclusive intervals, sorted, pairwise disjoint and non-adjacent (a gap of at least one
// integer between neighbours), so every integer of the set lies in exactly one interval.
//
// One instruction maps a predecessor p to an output v. Its preimage of a set S is the union of
//   executed: { p : condition(p) and op(p) in S } = op^-1(S) clipped to the condition's true domain,
//   skipped:  { p : not condition(p) and p in S } = S clipped to the false domain,
// because every p either satisfies the condition (and then v = op(p), with op a bijection of the
// integers: p = v - X for "acc + X", p = X - v for "X - acc") or does not (and then v = p). The
// condition is tested on the predecessor p, as in forward execution. Unconditional instructions have
// only the executed branch. By induction from the last instruction, starting with {target}, the set
// after reversing instructions k..n-1 is exactly the set of accumulators before instruction k from
// which the rest of the program ends at the target; after all instructions it is the complete set of
// valid initial accumulators.
//
// Order: translation keeps the order of intervals and reflection reverses it (traversing the output
// list backwards restores ascending order); clipping to a half-line keeps order and only drops or
// shortens intervals. Both maps are bijections, so gaps are preserved and each branch is itself
// normalized; the two branches are combined by one linear merge that coalesces overlapping and
// adjacent intervals.
//
// Supported domain: the mathematical problem is over all integers; sets are stored as int64
// intervals. Inverse endpoints are computed with checked arithmetic and, when they leave the int64
// range, are marked as lying beyond INT64_MIN or INT64_MAX. A true domain is a half-line (or all
// integers; "acc < INT64_MIN" holds for the integers below INT64_MIN), so it contains either every
// integer beyond an end of the range or none of them: if it does, those values are genuine
// predecessors of the remaining instructions that int64 cannot represent and std::overflow_error is
// thrown (they are never clipped away or truncated); if it does not, clipping to the domain removes
// them exactly. A returned set is therefore always the exact mathematical preimage. The rejection is
// conservative: it happens as soon as an intermediate set needs such values, even if an earlier
// instruction (reversed later) would have eliminated them from the final set. Nothing
// can leave the range when |target| + sum |X_i| <= INT64_MAX (magnitudeBound): each executed step
// maps p -> +-p + X_i and a skipped step is the identity, so every predecessor (and every
// intermediate endpoint) satisfies |p| <= |target| + sum |X_i|.

struct Interval {
    Value first = 0; // inclusive
    Value last = 0;  // inclusive, first <= last

    friend constexpr bool operator==(const Interval&, const Interval&) = default;
};

// Sorted, non-empty, disjoint and non-adjacent.
constexpr bool isNormalized(std::span<const Interval> intervals) {
    for (std::size_t i = 0; i < intervals.size(); ++i) {
        if (intervals[i].first > intervals[i].last) {
            return false;
        }
        // Adjacency without computing last + 1: a gap needs previous.last < next.first - 1.
        if (i > 0 && (intervals[i - 1].last >= intervals[i].first || intervals[i - 1].last == intervals[i].first - 1)) {
            return false;
        }
    }
    return true;
}

// Appends `next` to a normalized list whose last interval starts at or before `next`, coalescing
// it with that interval when they overlap or touch.
constexpr void appendCoalesced(std::vector<Interval>& intervals, Interval next) {
    if (!intervals.empty()) {
        Interval& back = intervals.back();
        if (back.last == maxValue || next.first <= back.last + 1) {
            back.last = std::max(back.last, next.last);
            return;
        }
    }
    intervals.push_back(next);
}

// Normalizes arbitrary non-empty intervals in place (sort by start, then coalesce).
constexpr void normalize(std::vector<Interval>& intervals) {
    std::sort(intervals.begin(), intervals.end(),
              [](const Interval& x, const Interval& y) { return x.first < y.first; });
    std::size_t kept = 0;
    for (std::size_t i = 0; i < intervals.size(); ++i) {
        if (kept > 0 && (intervals[kept - 1].last == maxValue || intervals[i].first <= intervals[kept - 1].last + 1)) {
            intervals[kept - 1].last = std::max(intervals[kept - 1].last, intervals[i].last);
        } else {
            intervals[kept++] = intervals[i];
        }
    }
    intervals.resize(kept);
}

namespace detail {

[[noreturn]] inline void preimageOverflow(std::size_t instruction) {
    throw std::overflow_error("instruction " + std::to_string(instruction) +
                              ": a predecessor accumulator lies outside the supported signed 64-bit range");
}

} // namespace detail

// An exact endpoint, or the side of the int64 range it lies beyond (value then clamped to that end).
enum class Side : std::uint8_t { below, inside, above };

struct Endpoint {
    Value value = 0;
    Side side = Side::inside;

    friend constexpr bool operator==(const Endpoint&, const Endpoint&) = default;
};

// a - b; when it does not fit, the sign of b tells the side (b > 0 undershoots, b < 0 overshoots).
constexpr Endpoint subtractEndpoint(Value a, Value b) {
    if (const std::optional<Value> difference = checkedSubtract(a, b)) {
        return {*difference, Side::inside};
    }
    return b > 0 ? Endpoint{minValue, Side::below} : Endpoint{maxValue, Side::above};
}

struct InverseImage {
    Endpoint first;
    Endpoint last;
};

// Every p with op(p) in `outputs`; op is a bijection, so this is the exact inverse image.
// "acc + X": p = v - X keeps the order; "X - acc": p = X - v reverses it.
constexpr InverseImage inverseImage(const Instruction& instruction, Interval outputs) {
    if (instruction.operation == Operation::add) {
        return {subtractEndpoint(outputs.first, instruction.operand), subtractEndpoint(outputs.last, instruction.operand)};
    }
    return {subtractEndpoint(instruction.operand, outputs.last), subtractEndpoint(instruction.operand, outputs.first)};
}

// Whether the condition's true domain contains the integers below INT64_MIN / above INT64_MAX.
constexpr bool domainExtendsBelow(Condition condition) {
    return condition != Condition::greater;
}
constexpr bool domainExtendsAbove(Condition condition) {
    return condition != Condition::less;
}

// The part of `interval` where the condition evaluates to `holds`; std::nullopt when empty.
//   acc < Y:  true domain p <= Y - 1, false domain p >= Y
//   acc > Y:  true domain p >= Y + 1, false domain p <= Y
// Y - 1 is only formed when the interval reaches Y, so Y > first >= INT64_MIN; Y + 1 only when the
// interval extends below Y + 1 and above Y, so Y < last <= INT64_MAX. Neither can overflow. The
// interval is an int64 interval, so a domain with no int64 member (acc < INT64_MIN, acc > INT64_MAX)
// yields nothing here; integers beyond the int64 range are handled by executedPredecessors.
constexpr std::optional<Interval> clipToDomain(Interval interval, const Instruction& instruction, bool holds) {
    const Value y = instruction.threshold;
    switch (instruction.condition) {
    case Condition::always:
        return holds ? std::optional<Interval>(interval) : std::nullopt;
    case Condition::less:
        if (holds) { // p < Y
            if (interval.first >= y) {
                return std::nullopt;
            }
            return Interval{interval.first, interval.last < y ? interval.last : y - 1};
        }
        if (interval.last < y) { // p >= Y
            return std::nullopt;
        }
        return Interval{std::max(interval.first, y), interval.last};
    case Condition::greater:
        if (holds) { // p > Y
            if (interval.last <= y) {
                return std::nullopt;
            }
            return Interval{interval.first > y ? interval.first : y + 1, interval.last};
        }
        if (interval.first > y) { // p <= Y
            return std::nullopt;
        }
        return Interval{interval.first, std::min(interval.last, y)};
    }
    throw std::logic_error("unknown condition");
}

// The executed branch for one output interval: op^-1(outputs) clipped to the true domain, or
// std::nullopt when empty. Throws std::overflow_error exactly when it contains an integer outside
// int64: a part beyond INT64_MIN lies in the domain unless the condition is "acc > Y", a part beyond
// INT64_MAX unless it is "acc < Y". Otherwise the clamped endpoint is removed by the clipping
// (Y + 1 > INT64_MIN, Y - 1 < INT64_MAX). `number` (1-based instruction) only labels the error.
constexpr std::optional<Interval> executedPredecessors(const Instruction& instruction, Interval outputs,
                                                       std::size_t number = 0) {
    const InverseImage image = inverseImage(instruction, outputs);
    if ((image.first.side == Side::below && domainExtendsBelow(instruction.condition)) ||
        (image.last.side == Side::above && domainExtendsAbove(instruction.condition))) {
        detail::preimageOverflow(number);
    }
    if (image.last.side == Side::below || image.first.side == Side::above) {
        return std::nullopt; // entirely beyond the range, and outside the domain
    }
    return clipToDomain(Interval{image.first.value, image.last.value}, instruction, true);
}

// Linear merge of two normalized lists into `result` (cleared first), coalescing across them.
constexpr void mergeNormalized(std::span<const Interval> a, std::span<const Interval> b, std::vector<Interval>& result) {
    result.clear();
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < a.size() || j < b.size()) {
        if (j == b.size() || (i < a.size() && a[i].first <= b[j].first)) {
            appendCoalesced(result, a[i++]);
        } else {
            appendCoalesced(result, b[j++]);
        }
    }
}

// Temporary lists reused across steps, so a whole reverse run allocates only while lists grow.
struct ReverseBuffers {
    std::vector<Interval> executed;
    std::vector<Interval> skipped;
};

// Preimage of the normalized set `outputs` under one instruction, written normalized to
// `predecessors` (which must not alias `outputs`). O(K) for K output intervals.
constexpr void reverseStep(const Instruction& instruction, std::span<const Interval> outputs,
                           std::vector<Interval>& predecessors, ReverseBuffers& buffers, std::size_t number = 0) {
    buffers.executed.clear();
    buffers.skipped.clear();
    const bool reflect = instruction.operation == Operation::subtractFrom;
    for (std::size_t k = 0; k < outputs.size(); ++k) {
        const Interval output = reflect ? outputs[outputs.size() - 1 - k] : outputs[k];
        if (const std::optional<Interval> p = executedPredecessors(instruction, output, number)) {
            buffers.executed.push_back(*p);
        }
    }
    if (instruction.condition != Condition::always) {
        for (const Interval& output : outputs) {
            if (const std::optional<Interval> p = clipToDomain(output, instruction, false)) {
                buffers.skipped.push_back(*p);
            }
        }
    }
    mergeNormalized(buffers.executed, buffers.skipped, predecessors);
}

constexpr std::vector<Interval> reverseStep(const Instruction& instruction, std::span<const Interval> outputs) {
    std::vector<Interval> predecessors;
    ReverseBuffers buffers;
    reverseStep(instruction, outputs, predecessors, buffers);
    return predecessors;
}

// The complete normalized set of initial accumulators for which the program ends at `target`.
constexpr std::vector<Interval> preimage(std::span<const Instruction> program, Value target) {
    std::vector<Interval> current{Interval{target, target}};
    std::vector<Interval> next;
    ReverseBuffers buffers;
    for (std::size_t i = program.size(); i-- > 0 && !current.empty();) {
        reverseStep(program[i], current, next, buffers, i + 1);
        current.swap(next);
    }
    return current;
}

// Number of integers in a normalized set. One interval holds last - first + 1 values, computed in
// uint64 (exact up to 2^64 - 1); the full int64 range (2^64 values) and any total of 2^64 or more
// throw std::overflow_error. Disjointness (checked) means no value is counted twice.
constexpr std::uint64_t countValues(std::span<const Interval> intervals) {
    if (!isNormalized(intervals)) {
        throw std::invalid_argument("countValues needs a normalized interval list");
    }
    std::uint64_t total = 0;
    for (const Interval& interval : intervals) {
        const std::uint64_t width = static_cast<std::uint64_t>(interval.last) - static_cast<std::uint64_t>(interval.first);
        if (width == std::numeric_limits<std::uint64_t>::max() ||
            total > std::numeric_limits<std::uint64_t>::max() - (width + 1)) {
            throw std::overflow_error("the number of initial accumulators does not fit in 64 bits");
        }
        total += width + 1;
    }
    return total;
}

// |target| + sum of |X_i|, or std::nullopt when it exceeds INT64_MAX. When it exists, every valid
// initial accumulator and every intermediate endpoint of preimage() lies within [-bound, bound], so
// preimage() cannot overflow.
constexpr std::optional<Value> magnitudeBound(std::span<const Instruction> program, Value target) {
    const auto magnitude = [](Value v) {
        return v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
    };
    constexpr auto limit = static_cast<std::uint64_t>(maxValue);
    std::uint64_t bound = magnitude(target);
    if (bound > limit) {
        return std::nullopt;
    }
    for (const Instruction& instruction : program) {
        const std::uint64_t x = magnitude(instruction.operand);
        if (x > limit - bound) {
            return std::nullopt;
        }
        bound += x;
    }
    return static_cast<Value>(bound);
}

inline constexpr Value part2Target = 2026;

constexpr std::uint64_t part2(std::span<const Instruction> program) {
    return countValues(preimage(program, part2Target));
}

} // namespace day11
