#include "day08.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <cmath>
#include <limits>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* description, int line) {
    if (!condition) {
        ++failures;
        std::cerr << "FAILED (line " << line << "): " << description << '\n';
    }
}

#define CHECK(condition) check((condition), #condition, __LINE__)

#define CHECK_THROWS(ExceptionType, expression)                                \
    do {                                                                       \
        bool thrown = false;                                                   \
        try {                                                                  \
            (void)(expression);                                                \
        } catch (const ExceptionType&) {                                       \
            thrown = true;                                                     \
        } catch (...) {                                                        \
        }                                                                      \
        check(thrown, #expression " throws " #ExceptionType, __LINE__);        \
    } while (false)

using day08::lengthAfter;
using day08::Puzzle;
using day08::stepsToReach;

constexpr std::uint64_t uint64Max = std::numeric_limits<std::uint64_t>::max();

// ---- Compile-time checks ----

static_assert(lengthAfter(5, 0) == 5);
static_assert(lengthAfter(5, 1) == 6);
static_assert(lengthAfter(5, 4) == 15);
static_assert(lengthAfter(8, 58) == 1719);
static_assert(lengthAfter(0, 4294967295) == 9223372034707292160); // (2^32 - 1) 2^32 / 2, exact
static_assert(lengthAfter(0, 6074000999) == 18446744070963499500); // the largest exact value
static_assert(lengthAfter(0, 6074001000) == uint64Max);            // saturates
static_assert(lengthAfter(uint64Max, 1) == uint64Max);
static_assert(lengthAfter(1, uint64Max) == uint64Max);
static_assert(stepsToReach(5, 5) == 0);
static_assert(stepsToReach(5, 6) == 1);
static_assert(stepsToReach(5, 7) == 2);
static_assert(stepsToReach(5, 67) == 11); // 5 + 55 < 67 <= 5 + 66
static_assert(stepsToReach(1, uint64Max) == 6074001000);
static_assert(day08::passwordEnd(60, 8) == 67);
static_assert(day08::passwordEnd(1, uint64Max) == uint64Max);
static_assert(day08::extend("abcde", 15) == "abcdeacbedccaed");
static_assert(day08::password(Puzzle{"abcde", 60, 8}) == "dceacbed");

// ---- Independent references ----

// Straightforward generation with substring extraction and reversal; empty if a source range is missing.
std::optional<std::pair<std::string, std::uint64_t>> referenceExtend(const std::string& seed, std::uint64_t required) {
    std::string text = seed;
    std::uint64_t n = 1;
    for (; text.size() < required; ++n) {
        if (text.size() < 2 * n - 1) {
            return std::nullopt;
        }
        std::string block = text.substr(n - 1, n);
        std::reverse(block.begin(), block.end());
        text += block;
    }
    return std::pair{text, n - 1};
}

std::optional<std::string> referencePassword(const std::string& seed, std::uint64_t start, std::uint64_t length) {
    const auto extended = referenceExtend(seed, start - 1 + length);
    if (!extended) {
        return std::nullopt;
    }
    return extended->first.substr(start - 1, length);
}

// Without generating anything: a 0-based position in block N (which starts at L(N-1)) at offset k came
// from position 2N - 2 - k; repeat until the position lies in the seed.
std::optional<char> referenceCharAt(const std::string& seed, std::uint64_t position) {
    while (position >= seed.size()) {
        std::uint64_t blockStart = seed.size();
        std::uint64_t n = 1;
        while (blockStart + n <= position) {
            blockStart += n;
            ++n;
        }
        const std::uint64_t source = 2 * n - 2 - (position - blockStart);
        if (source >= blockStart) {
            return std::nullopt; // not yet generated when block n was appended
        }
        position = source;
    }
    return seed[position];
}

std::string password(const std::string& seed, std::uint64_t start, std::uint64_t length) {
    return day08::password(Puzzle{seed, start, length});
}

Puzzle parseText(const std::string& text) {
    std::istringstream stream(text);
    return day08::parsePuzzle(stream);
}

// ---- Fixed cases ----

void testExample() {
    const char* const generated[] = {"abcde", "abcdea", "abcdeacb", "abcdeacbedc", "abcdeacbedccaed"};
    for (std::uint64_t steps = 0; steps < std::size(generated); ++steps) {
        CHECK(day08::extend("abcde", lengthAfter(5, steps)) == generated[steps]);
        CHECK(referenceExtend("abcde", lengthAfter(5, steps))->first == generated[steps]);
    }
    // Only as many steps as needed: 12 characters, one more than step 3 provides, need step 4.
    CHECK(day08::extend("abcde", 12) == "abcdeacbedccaed");

    const Puzzle puzzle = parseText("Seed: abcde\nPassword start: 60\nPassword length: 8\n");
    CHECK(puzzle.seed == "abcde" && puzzle.start == 60 && puzzle.length == 8);
    CHECK(day08::password(puzzle) == "dceacbed");
    CHECK(referencePassword("abcde", 60, 8) == "dceacbed");
    CHECK(day08::extend("abcde", 67).size() == lengthAfter(5, 11)); // 11 steps, 71 characters
}

void testRanges() {
    const std::string seed = "abcde";
    // Inside the seed, crossing the seed boundary, the whole first block.
    CHECK(password(seed, 1, 5) == "abcde");
    CHECK(password(seed, 2, 3) == "bcd");
    CHECK(password(seed, 5, 1) == "e");
    CHECK(password(seed, 4, 4) == "deac");
    CHECK(password(seed, 6, 1) == "a");

    // Block n occupies 1-based positions L(n-1)+1 .. L(n): start at, end at, and span block boundaries.
    for (std::uint64_t n = 1; n <= 60; ++n) {
        const std::uint64_t first = lengthAfter(5, n - 1) + 1;
        const std::uint64_t last = lengthAfter(5, n);
        CHECK(password(seed, first, n) == referencePassword(seed, first, n)); // exactly block n
        CHECK(password(seed, first, 1) == referencePassword(seed, first, 1)); // starts at a boundary
        CHECK(password(seed, last, 1) == referencePassword(seed, last, 1));   // ends at a boundary
        CHECK(password(seed, last, 2) == referencePassword(seed, last, 2));   // crosses one boundary
        CHECK(day08::extend(seed, last).size() == last && day08::extend(seed, last + 1).size() == lengthAfter(5, n + 1));
    }
    CHECK(password(seed, 3, 200) == referencePassword(seed, 3, 200)); // many blocks
    CHECK(password(seed, 1, 1830) == referencePassword(seed, 1, 1830));

    // Single characters at every position, against the generation-free reference.
    const std::string text = day08::extend(seed, 3000);
    for (std::uint64_t position = 1; position <= 3000; ++position) {
        CHECK(password(seed, position, 1) == std::string(1, *referenceCharAt(seed, position - 1)));
        CHECK(text[position - 1] == *referenceCharAt(seed, position - 1));
    }
}

void testSeeds() {
    // Repeated letters and distinct letters.
    CHECK(password("aaaa", 1, 300) == std::string(300, 'a'));
    CHECK(password("abab", 17, 40) == referencePassword("abab", 17, 40));
    CHECK(password("abcdefghijklmnopqrstuvwxyz", 300, 50) == referencePassword("abcdefghijklmnopqrstuvwxyz", 300, 50));
    CHECK(password("A1!~", 1, 64) == referencePassword("A1!~", 1, 64)); // any printable ASCII

    // Two characters is the minimum that can be extended indefinitely.
    CHECK(password("xy", 1, 10) == "xyxxyyxxxy");
    CHECK(password("xy", 5000, 30) == referencePassword("xy", 5000, 30));

    // A one-character seed can be extended once: "z" -> "zz"; step 2 needs a third character.
    CHECK(password("z", 1, 1) == "z");
    CHECK(password("z", 2, 1) == "z");
    CHECK(password("z", 1, 2) == "zz");
    CHECK(day08::extend("z", 2) == "zz");
    CHECK_THROWS(std::invalid_argument, password("z", 3, 1));
    CHECK_THROWS(std::invalid_argument, password("z", 1, 3));
    CHECK(!referencePassword("z", 3, 1) && !referenceCharAt("z", 2));
    for (std::uint64_t k = 3; k <= 2000; ++k) { // no lookup chain may slip past the missing position 3
        CHECK_THROWS(std::invalid_argument, day08::characterAt("z", k));
    }
    CHECK_THROWS(std::invalid_argument, day08::characterAt("z", uint64Max));
    CHECK_THROWS(std::invalid_argument, day08::extend("", 1));
}

void testInvalidParameters() {
    CHECK_THROWS(std::invalid_argument, password("abcde", 0, 1)); // positions are 1-based
    CHECK_THROWS(std::invalid_argument, password("abcde", 1, 0));
    CHECK_THROWS(std::invalid_argument, password("", 1, 1));
    CHECK_THROWS(std::overflow_error, day08::passwordEnd(uint64Max, 2));
    CHECK_THROWS(std::overflow_error, day08::passwordEnd(2, uint64Max));
    CHECK(day08::passwordEnd(uint64Max, 1) == uint64Max);
    CHECK(password("abcde", uint64Max, 1) == "d"); // random access reaches the last uint64 position
    CHECK_THROWS(std::length_error, password("abcde", 1, uint64Max)); // the password itself is too long
    CHECK_THROWS(std::length_error, day08::extend("abcde", uint64Max));
}

void testParsing() {
    CHECK(day08::password(parseText("Seed: abcde\r\nPassword start: 60\r\nPassword length: 8\r\n")) == "dceacbed");
    CHECK(day08::password(parseText("Seed: abcde\nPassword start: 60\nPassword length: 8")) == "dceacbed");
    CHECK(day08::password(parseText("\nSeed: abcde\n\nPassword start: 060\nPassword length: 8\n\n")) == "dceacbed");
    const Puzzle big = parseText("Seed: ab\nPassword start: 18446744073709551615\nPassword length: 1");
    CHECK(big.start == uint64Max && big.length == 1);

    for (const char* text :
         {"", "\n", "\r\n", "Seed: abcde\nPassword start: 60", "Seed: abcde", "Password start: 60\nPassword length: 8",
          "Password start: 60\nSeed: abcde\nPassword length: 8", "Seed: abcde\nPassword start: 60\nPassword length: 8\nx",
          "Seed: abcde\nPassword start: 60\nPassword length: 8\nSeed: x", "Seed:abcde\nPassword start: 60\nPassword length: 8",
          "seed: abcde\nPassword start: 60\nPassword length: 8", "Seed: \nPassword start: 60\nPassword length: 8",
          "Seed: ab cd\nPassword start: 60\nPassword length: 8", "Seed: ab\tcd\nPassword start: 60\nPassword length: 8",
          "Seed:  abcde\nPassword start: 60\nPassword length: 8", "Seed: abcde\nPassword start:60\nPassword length: 8",
          "Seed: abcde\nPassword start: +60\nPassword length: 8", "Seed: abcde\nPassword start: -60\nPassword length: 8",
          "Seed: abcde\nPassword start: 6x\nPassword length: 8", "Seed: abcde\nPassword start: \nPassword length: 8",
          "Seed: abcde\nPassword start: 60 \nPassword length: 8", "Seed: abcde\nPassword start: 1e3\nPassword length: 8",
          "Seed: abcde\nPassword start: 60\nPassword length: 0x8",
          "Seed: abcde\nPassword start: 18446744073709551616\nPassword length: 8",
          "Seed: abcde\nPassword start: 60\nPassword length: 99999999999999999999",
          "Seed: abcd\xc3\xa9\nPassword start: 60\nPassword length: 8"}) {
        CHECK_THROWS(std::invalid_argument, parseText(text));
    }
    // Syntactically valid, semantically invalid: rejected by the solver.
    CHECK_THROWS(std::invalid_argument, day08::password(parseText("Seed: abcde\nPassword start: 0\nPassword length: 8")));
    CHECK_THROWS(std::invalid_argument, day08::password(parseText("Seed: abcde\nPassword start: 1\nPassword length: 0")));
}

// ---- Generated cases ----

void testGenerated() {
    std::mt19937_64 generator(8);
    for (int sample = 0; sample < 400; ++sample) {
        const std::size_t alphabet = 1 + generator() % 26; // small alphabets give repeated letters
        std::string seed;
        for (std::size_t size = 1 + generator() % 12; seed.size() < size;) {
            seed += static_cast<char>('a' + generator() % alphabet);
        }
        const std::uint64_t start = 1 + generator() % 4000;
        const std::uint64_t length = 1 + generator() % 150;
        const std::optional<std::string> expected = referencePassword(seed, start, length);
        if (!expected) {
            CHECK(seed.size() == 1); // only one-character seeds run out of source characters
            CHECK_THROWS(std::invalid_argument, password(seed, start, length));
            continue;
        }
        const std::string actual = password(seed, start, length);
        CHECK(actual == *expected);
        for (std::uint64_t i = 0; i < length; i += 1 + length / 8) {
            CHECK(actual[i] == *referenceCharAt(seed, start - 1 + i));
        }
        // Minimal number of steps, and the length formula.
        const auto reference = referenceExtend(seed, start - 1 + length);
        CHECK(stepsToReach(seed.size(), start - 1 + length) == reference->second);
        CHECK(day08::extend(seed, start - 1 + length).size() == lengthAfter(seed.size(), reference->second));
    }
    // A distant position, checked without generating the string in the reference.
    const std::string far = password("qz", 5'000'000, 24);
    for (std::uint64_t i = 0; i < 24; ++i) {
        CHECK(far[i] == *referenceCharAt("qz", 5'000'000 - 1 + i));
    }
}

// ---- Random access (both parts) ----

static_assert(day08::sourcePosition(5, 6) == 1);                                       // block 1: "a"
static_assert(day08::sourcePosition(5, 7) == 3 && day08::sourcePosition(5, 8) == 2); // block 2: reverse of 2..3
static_assert(day08::characterAt("abcde", 15) == 'd');
static_assert(day08::part2Puzzle(Puzzle{"abcde", 60, 8}).start == 100'000'000'000'060);
static_assert(day08::password(day08::part2Puzzle(Puzzle{"abcde", 60, 8})) == "edebcaac");

// T(n) >= d without forming n(n + 1): with the even factor halved, x * y >= d exactly when x >= ceil(d / y).
bool triangleAtLeast(std::uint64_t n, std::uint64_t d) {
    if (n == 0) {
        return d == 0;
    }
    const std::uint64_t x = n % 2 == 0 ? n / 2 : n;
    const std::uint64_t y = n % 2 == 0 ? n + 1 : (n + 1) / 2;
    return x >= d / y + (d % y != 0 ? 1 : 0);
}

// T(m) for a value known to fit.
std::uint64_t triangle(std::uint64_t m) { return m % 2 == 0 ? (m / 2) * (m + 1) : m * ((m + 1) / 2); }

// Smallest n with S + T(n) >= position, determined differently from production: a floating-point
// estimate of sqrt(2d), corrected with exact division-based comparisons.
std::uint64_t referenceStep(std::uint64_t seedLength, std::uint64_t position) {
    const std::uint64_t d = position - seedLength;
    auto n = static_cast<std::uint64_t>(std::sqrt(2.0L * static_cast<long double>(d)));
    while (!triangleAtLeast(n, d)) {
        ++n;
    }
    while (n > 0 && triangleAtLeast(n - 1, d)) {
        --n;
    }
    return n;
}

// The chain of positions a lookup visits, and the character it ends at.
struct Trace {
    char character = 0;
    std::vector<std::uint64_t> positions;
};

Trace referenceTrace(const std::string& seed, std::uint64_t position) {
    Trace trace;
    trace.positions.push_back(position);
    while (position > seed.size()) {
        const std::uint64_t n = referenceStep(seed.size(), position);
        const std::uint64_t before = seed.size() + triangle(n - 1);
        position = 2 * n - (position - before);
        trace.positions.push_back(position);
    }
    trace.character = seed[position - 1];
    return trace;
}

std::string randomSeed(std::mt19937_64& generator, std::size_t minimumLength) {
    const std::size_t alphabet = 1 + generator() % 26;
    std::string seed;
    for (std::size_t size = minimumLength + generator() % (13 - minimumLength); seed.size() < size;) {
        seed += static_cast<char>('a' + generator() % alphabet);
    }
    return seed;
}

void testRandomAccess() {
    const std::string generated = "abcdeacbedccaed";
    for (std::uint64_t k = 1; k <= generated.size(); ++k) {
        CHECK(day08::characterAt("abcde", k) == generated[k - 1]);
    }

    // First and last position of every block, and the step on either side of each boundary.
    for (std::uint64_t n = 1; n <= 3000; ++n) {
        const std::uint64_t first = lengthAfter(5, n - 1) + 1;
        const std::uint64_t last = lengthAfter(5, n);
        CHECK(day08::sourcePosition(5, first) == 2 * n - 1); // R = 1
        CHECK(day08::sourcePosition(5, last) == n);          // R = n
        CHECK(stepsToReach(5, first - 1) == n - 1 && stepsToReach(5, first) == n);
        CHECK(stepsToReach(5, last) == n && stepsToReach(5, last + 1) == n + 1);
        CHECK(referenceStep(5, first) == n && referenceStep(5, last) == n);
    }
    CHECK_THROWS(std::invalid_argument, day08::sourcePosition(5, 5)); // inside the seed
    CHECK_THROWS(std::invalid_argument, day08::characterAt("abcde", 0));
    CHECK_THROWS(std::invalid_argument, day08::characterAt("", 1));

    // Every character of many explicitly generated strings, and the invariants of every mapping.
    std::mt19937_64 generator(88);
    std::size_t compared = 0;
    for (int sample = 0; sample < 300; ++sample) {
        const std::string seed = randomSeed(generator, 1);
        if (seed.size() == 1) {
            CHECK(day08::characterAt(seed, 1) == seed[0] && day08::characterAt(seed, 2) == seed[0]);
            CHECK_THROWS(std::invalid_argument, day08::characterAt(seed, 3));
            continue;
        }
        const std::string text = referenceExtend(seed, 2000 + generator() % 3000)->first;
        for (std::uint64_t k = 1; k <= text.size(); ++k) {
            CHECK(day08::characterAt(seed, k) == text[k - 1]);
        }
        compared += text.size();

        for (int t = 0; t < 40; ++t) {
            std::uint64_t k = t % 2 == 0 ? 1 + generator() % text.size() : std::max<std::uint64_t>(generator(), 1);
            while (k > seed.size()) {
                const std::uint64_t n = stepsToReach(seed.size(), k);
                const std::uint64_t next = day08::sourcePosition(seed.size(), k);
                CHECK(next < k);                                 // strictly smaller
                CHECK(next <= lengthAfter(seed.size(), n - 1)); // existed before step n
                CHECK(next >= n && next <= 2 * n - 1);           // inside the source interval n .. 2n-1
                k = next;
            }
            CHECK(k >= 1 && k <= seed.size());
        }
    }
    CHECK(compared > 500'000);
}

void testLargePositions() {
    // Expected values from an external arbitrary-precision verification (exact isqrt step search).
    CHECK(password("abcde", uint64Max - 7, 8) == "edeacced");
    CHECK(password("ab", uint64Max - 3, 4) == "aaab");
    CHECK(password("vnjqwtdb", uint64Max - 15, 16) == "djqwnjdbvqwtdjqw");
    // Across the block boundary near 10^14: block 14142136 ends at position 100000012392321.
    CHECK(stepsToReach(5, 100'000'012'392'321) == 14'142'136 && stepsToReach(5, 100'000'012'392'322) == 14'142'137);
    CHECK(password("abcde", 100'000'012'392'318, 8) == "cdebbcca");
    // The block containing 2^64 - 1 ends beyond the uint64 range.
    CHECK(stepsToReach(0, uint64Max) == 6'074'001'000 && referenceStep(0, uint64Max) == 6'074'001'000);
    CHECK(stepsToReach(2, uint64Max) == referenceStep(2, uint64Max));

    // Production against the reference, which finds the step differently, at random large positions.
    std::mt19937_64 generator(1414);
    for (int i = 0; i < 20000; ++i) {
        const std::string seed = randomSeed(generator, 2);
        const std::uint64_t k = i % 2 == 0 ? std::max<std::uint64_t>(generator(), 1)
                                           : 100'000'000'000'000 + generator() % 100'000'000'000'000;
        const Trace trace = referenceTrace(seed, k);
        CHECK(day08::characterAt(seed, k) == trace.character);
        CHECK(seed.find(trace.character) != std::string::npos);
        CHECK(stepsToReach(seed.size(), k) == referenceStep(seed.size(), k));
    }
    for (std::uint64_t k = uint64Max; k > uint64Max - 3000; --k) {
        CHECK(day08::characterAt("abcde", k) == referenceTrace("abcde", k).character);
    }

    // A password agrees with its characters looked up one by one.
    const std::string near = password("qzx", uint64Max - 99, 100);
    for (std::uint64_t i = 0; i < 100; ++i) {
        CHECK(near[i] == day08::characterAt("qzx", uint64Max - 99 + i));
    }
}

void testPart2() {
    const Puzzle example = parseText("Seed: abcde\nPassword start: 60\nPassword length: 8\n");
    const Puzzle shifted = day08::part2Puzzle(example);
    CHECK(shifted.seed == "abcde" && shifted.start == 100'000'000'000'060 && shifted.length == 8);
    CHECK(day08::password(shifted) == "edebcaac");
    CHECK(day08::password(example) == "dceacbed"); // Part 1 unchanged

    // The offset addition and the end position are both checked.
    const std::uint64_t lastStart = uint64Max - day08::part2Offset;
    CHECK(day08::part2Puzzle(Puzzle{"ab", lastStart, 1}).start == uint64Max);
    CHECK(day08::password(day08::part2Puzzle(Puzzle{"ab", lastStart, 1})) == "b");
    CHECK_THROWS(std::overflow_error, day08::part2Puzzle(Puzzle{"ab", lastStart + 1, 1}));
    CHECK_THROWS(std::overflow_error, day08::password(day08::part2Puzzle(Puzzle{"ab", lastStart, 2})));
    CHECK_THROWS(std::invalid_argument, day08::part2Puzzle(Puzzle{"ab", 0, 1})); // invalid input start
    CHECK_THROWS(std::invalid_argument, day08::password(day08::part2Puzzle(Puzzle{"ab", 1, 0})));
    CHECK_THROWS(std::invalid_argument, day08::password(day08::part2Puzzle(Puzzle{"z", 1, 1}))); // one character
}

} // namespace

int main() {
    try {
        testExample();
        testRanges();
        testSeeds();
        testInvalidParameters();
        testParsing();
        testGenerated();
        testRandomAccess();
        testLargePositions();
        testPart2();
    } catch (const std::exception& error) {
        std::cerr << "FAILED: unexpected exception: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day08 tests passed\n";
    return EXIT_SUCCESS;
}
