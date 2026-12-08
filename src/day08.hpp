#pragma once

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace day08 {

struct Puzzle {
    std::string seed;
    std::uint64_t start = 0;  // 1-based position of the password's first character
    std::uint64_t length = 0; // number of password characters
};

// ---- Extension arithmetic ----

// L(N) = seedLength + N(N + 1)/2: step n appends n characters. Saturates at UINT64_MAX instead of wrapping.
constexpr std::uint64_t lengthAfter(std::uint64_t seedLength, std::uint64_t steps) {
    constexpr std::uint64_t max = std::numeric_limits<std::uint64_t>::max();
    if (steps == max) {
        return max;
    }
    std::uint64_t a = steps;
    std::uint64_t b = steps + 1;
    (a % 2 == 0 ? a : b) /= 2; // halve the even factor, so the product is exact
    if (a != 0 && b > max / a) {
        return max;
    }
    const std::uint64_t triangle = a * b;
    return triangle > max - seedLength ? max : seedLength + triangle;
}

// Fewest steps N with lengthAfter(seedLength, N) >= required (binary search; at most ~2^33 steps exist).
constexpr std::uint64_t stepsToReach(std::uint64_t seedLength, std::uint64_t required) {
    std::uint64_t high = 1;
    while (lengthAfter(seedLength, high) < required) {
        high *= 2; // lengthAfter(_, 2^33) saturates, so this stops by then
    }
    std::uint64_t low = 0;
    while (low < high) {
        const std::uint64_t middle = low + (high - low) / 2;
        if (lengthAfter(seedLength, middle) >= required) {
            high = middle;
        } else {
            low = middle + 1;
        }
    }
    return low;
}

// Number of characters needed: 1-based start and length -> 0-based exclusive end, start - 1 + length.
constexpr std::uint64_t passwordEnd(std::uint64_t start, std::uint64_t length) {
    if (start == 0) {
        throw std::invalid_argument("password start must be at least 1 (positions are 1-based)");
    }
    if (length == 0) {
        throw std::invalid_argument("password length must be at least 1");
    }
    if (length > std::numeric_limits<std::uint64_t>::max() - (start - 1)) {
        throw std::overflow_error("password end position exceeds the 64-bit range");
    }
    return start - 1 + length;
}

// ---- Explicit generation ----

// The seed extended by the fewest steps that make it at least `required` characters long. The solver uses
// random access instead (below); this materializing version is kept as an independent cross-check.
// Step n (1-based) reverses the n characters at 1-based positions n .. 2n-1 (0-based n-1 .. 2n-2) and
// appends them, so the string must already hold 2n - 1 characters. Before step n it holds
// s + (n-1)n/2, which is at least 2n - 1 for every n whenever s >= 2 (the tightest steps are n = 2 and 3);
// a one-character seed therefore fails at step 2.
// The final length is known in advance, so the string is allocated once; characters are read by index
// (never through iterators, pointers or views that a reallocation could invalidate).
constexpr std::string extend(std::string_view seed, std::uint64_t required) {
    if (seed.empty()) {
        throw std::invalid_argument("the seed must not be empty");
    }
    const std::uint64_t steps = stepsToReach(seed.size(), required);
    const std::uint64_t finalLength = lengthAfter(seed.size(), steps);
    std::string text;
    if (finalLength > text.max_size()) {
        throw std::length_error("the generated string would exceed the maximum string size");
    }
    text.reserve(static_cast<std::size_t>(finalLength));
    text.append(seed);
    for (std::size_t n = 1; n <= static_cast<std::size_t>(steps); ++n) {
        if (text.size() < 2 * n - 1) {
            throw std::invalid_argument("step " + std::to_string(n) + " needs " + std::to_string(2 * n - 1) +
                                        " characters but the string has only " + std::to_string(text.size()) +
                                        " (a one-character seed can only be extended once)");
        }
        for (std::size_t i = 2 * n - 1; i-- > n - 1;) {
            text.push_back(text[i]); // push_back takes the character by value
        }
    }
    return text;
}

// ---- Random access (both parts) ----
//
// 1-based positions. Before step N the string has L(N-1) = S + T(N-1) characters, and step N appends
// positions L(N-1)+1 .. L(N). So a generated position K > S lies in block N, the fewest steps with
// L(N) >= K (L increases strictly), at offset R = K - L(N-1), 1 <= R <= N. The block is the reverse of
// positions N .. 2N-1: its R-th character is position 2N-1 - (R-1) = 2N - R, so R = 1 maps to 2N - 1 and
// R = N maps to N. For S >= 2 that source existed before step N (see extend), so K' = 2N - R <= L(N-1) < K:
// every mapping moves to a strictly smaller position, and K' <= 2N - 1 = O(sqrt K) makes the number of
// mappings O(log log K). Seeds shorter than 2 only have 2S positions (rejected beyond that).
//
// The whole uint64 range is supported: stepsToReach compares with the saturating L, so a block whose end
// exceeds 2^64 - 1 is still found correctly, and L(N-1) < K is exact.

// The position that generated position `position` (> seed length) was copied from.
constexpr std::uint64_t sourcePosition(std::uint64_t seedLength, std::uint64_t position) {
    if (position <= seedLength) {
        throw std::invalid_argument("position " + std::to_string(position) + " is part of the seed");
    }
    // Shorter seeds stop early (see extend): a one-character seed has 2 positions, an empty one none.
    if (seedLength < 2 && position > 2 * seedLength) {
        throw std::invalid_argument("position " + std::to_string(position) + " does not exist: a seed of length " +
                                    std::to_string(seedLength) + " can only be extended to " +
                                    std::to_string(2 * seedLength) + " characters");
    }
    const std::uint64_t step = stepsToReach(seedLength, position);
    const std::uint64_t before = lengthAfter(seedLength, step - 1); // exact: before < position
    return 2 * step - (position - before);                           // step < 2^33, so 2 * step fits

}

// The character at a 1-based position of the (conceptually) infinitely extended seed.
constexpr char characterAt(std::string_view seed, std::uint64_t position) {
    if (seed.empty()) {
        throw std::invalid_argument("the seed must not be empty");
    }
    if (position == 0) {
        throw std::invalid_argument("positions are 1-based");
    }
    while (position > seed.size()) {
        position = sourcePosition(seed.size(), position);
    }
    return seed[static_cast<std::size_t>(position - 1)];
}

// The `length` characters starting at 1-based `start`, looked up one by one; nothing else is generated.
constexpr std::string password(const Puzzle& puzzle) {
    passwordEnd(puzzle.start, puzzle.length); // validates start, length and the end position
    std::string result;
    if (puzzle.length > result.max_size()) {
        throw std::length_error("the password would exceed the maximum string size");
    }
    result.reserve(static_cast<std::size_t>(puzzle.length));
    for (std::uint64_t i = 0; i < puzzle.length; ++i) {
        result.push_back(characterAt(puzzle.seed, puzzle.start + i));
    }
    return result;
}

inline constexpr std::uint64_t part2Offset = 100'000'000'000'000;

// Part 2: the same puzzle with the start moved by part2Offset.
constexpr Puzzle part2Puzzle(Puzzle puzzle) {
    if (puzzle.start == 0) {
        throw std::invalid_argument("password start must be at least 1 (positions are 1-based)");
    }
    if (puzzle.start > std::numeric_limits<std::uint64_t>::max() - part2Offset) {
        throw std::overflow_error("password start + " + std::to_string(part2Offset) + " exceeds the 64-bit range");
    }
    puzzle.start += part2Offset;
    return puzzle;
}

// ---- Parsing ----

namespace detail {

[[noreturn]] inline void fail(std::size_t lineNumber, const std::string& message) {
    throw std::invalid_argument("line " + std::to_string(lineNumber) + ": " + message);
}

// Unsigned decimal digits only.
inline std::uint64_t parseNumber(std::string_view text, std::size_t lineNumber) {
    if (text.empty() || text.find_first_not_of("0123456789") != std::string_view::npos) {
        fail(lineNumber, "expected an unsigned decimal number but got \"" + std::string(text) + "\"");
    }
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        fail(lineNumber, "number \"" + std::string(text) + "\" exceeds the 64-bit range");
    }
    return value;
}

} // namespace detail

// Exactly three lines, in this order (blank lines and a trailing '\r' are ignored):
//   Seed: <printable ASCII characters without spaces>
//   Password start: <1-based position>
//   Password length: <count>
inline Puzzle parsePuzzle(std::istream& input) {
    static constexpr std::array<std::string_view, 3> labels{"Seed: ", "Password start: ", "Password length: "};
    std::array<std::string, 3> values;
    std::array<std::size_t, 3> valueLines{};
    std::size_t count = 0;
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
        if (count == labels.size()) {
            detail::fail(lineNumber, "unexpected extra line \"" + line + "\"");
        }
        if (!line.starts_with(labels[count])) {
            detail::fail(lineNumber, "expected \"" + std::string(labels[count]) + "...\" but got \"" + line + "\"");
        }
        values[count] = line.substr(labels[count].size());
        valueLines[count] = lineNumber;
        ++count;
    }

    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    if (count < labels.size()) {
        throw std::invalid_argument("missing \"" + std::string(labels[count].substr(0, labels[count].size() - 1)) +
                                    "\" line");
    }

    Puzzle puzzle;
    puzzle.seed = values[0];
    if (puzzle.seed.empty()) {
        detail::fail(valueLines[0], "the seed must not be empty");
    }
    for (const char c : puzzle.seed) {
        if (c <= ' ' || c > '~') {
            detail::fail(valueLines[0], "the seed may only contain printable ASCII characters without spaces");
        }
    }
    puzzle.start = detail::parseNumber(values[1], valueLines[1]);
    puzzle.length = detail::parseNumber(values[2], valueLines[2]);
    return puzzle;
}

} // namespace day08
