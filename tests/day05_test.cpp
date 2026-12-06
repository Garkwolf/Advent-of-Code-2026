#include "day05.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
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

using day05::Button;
using day05::Operation;
using day05::Value;

constexpr Value maxValue = std::numeric_limits<Value>::max();

// ---- Individual operations, verified at compile time ----

// Append
static_assert(day05::append(0, 9) == 9);       // 0 is replaced
static_assert(day05::append(0, 0) == 0);
static_assert(day05::append(0, 123) == 123);
static_assert(day05::append(9, 9) == 99);
static_assert(day05::append(12, 345) == 12345); // multiple digits
static_assert(day05::append(7, 0) == 70);      // appending zero
static_assert(day05::append(5, 10) == 510);
// Multiply / divide
static_assert(day05::press({Operation::Multiply, 9}, 9) == 81);
static_assert(day05::press({Operation::Multiply, 9}, 0) == 0);
static_assert(day05::press({Operation::Multiply, 0}, 42) == 0);
static_assert(day05::press({Operation::Divide, 2}, 8) == 4);  // no remainder
static_assert(day05::press({Operation::Divide, 2}, 9) == 4);  // rounds down
static_assert(day05::press({Operation::Divide, 3}, 2) == 0);
static_assert(day05::press({Operation::Divide, 1}, 17) == 17);
// Replace
static_assert(day05::replaceDigit(81, 1, 9) == 89);   // one match
static_assert(day05::replaceDigit(1111, 1, 9) == 9999); // all matches
static_assert(day05::replaceDigit(121, 1, 9) == 929);
static_assert(day05::replaceDigit(456, 1, 9) == 456);  // no match
static_assert(day05::replaceDigit(0, 0, 7) == 7);      // the screen showing 0
static_assert(day05::replaceDigit(0, 1, 9) == 0);
static_assert(day05::replaceDigit(100, 0, 7) == 177);  // replacing zeros
static_assert(day05::replaceDigit(19, 1, 0) == 9);     // leading zero vanishes
static_assert(day05::replaceDigit(1101, 1, 0) == 0);   // "0000"
static_assert(day05::replaceDigit(110, 1, 0) == 0);
static_assert(day05::replaceDigit(5, 5, 5) == 5);
// Octal
static_assert(day05::octalAsDecimal(0) == 0);
static_assert(day05::octalAsDecimal(7) == 7);
static_assert(day05::octalAsDecimal(8) == 10);
static_assert(day05::octalAsDecimal(64) == 100);
static_assert(day05::octalAsDecimal(123) == 173);
static_assert(day05::octalAsDecimal(*day05::octalAsDecimal(123)) == 255); // 123 -> 173 -> 255
static_assert(day05::octalAsDecimal(81) == 121);
// Backspace
static_assert(day05::backspace(123) == 12);
static_assert(day05::backspace(10) == 1);
static_assert(day05::backspace(7) == 0);
static_assert(day05::backspace(0) == 0);
// Parsing
static_assert(day05::parseButton("[9]") == Button{Operation::Append, 9});
static_assert(day05::parseButton("[*6]") == Button{Operation::Multiply, 6});
static_assert(day05::parseButton("[/3]") == Button{Operation::Divide, 3});
static_assert(day05::parseButton("[1->9]") == Button{Operation::Replace, 1, 9});
static_assert(day05::parseButton("[oct]") == Button{Operation::Octal});
static_assert(day05::parseButton("[bksp]") == Button{Operation::Backspace});

void testOperationsAtLimits() {
    // 20 digits fit in 64 bits only up to 18446744073709551615.
    CHECK(day05::append(1844674407370955161, 5) == maxValue);
    CHECK(!day05::append(1844674407370955161, 6));
    CHECK(!day05::append(1, 18446744073709551615u));
    CHECK(!day05::append(maxValue, 0));
    CHECK_THROWS(std::overflow_error, day05::press({Operation::Append, 0}, maxValue));
    CHECK(day05::press({Operation::Multiply, 2}, maxValue / 2) == maxValue - 1);
    CHECK_THROWS(std::overflow_error, day05::press({Operation::Multiply, 2}, maxValue / 2 + 1));
    CHECK(day05::press({Operation::Divide, maxValue}, maxValue) == 1);
    CHECK(day05::replaceDigit(maxValue, 9, 0) == maxValue - 9'000'000);
    CHECK(day05::replaceDigit(maxValue, 1, 1) == maxValue);
    CHECK(!day05::replaceDigit(maxValue, 1, 2)); // leading digit grows
    CHECK(!day05::replaceDigit(10'000'000'000'000'000'000u, 0, 9));
    CHECK_THROWS(std::overflow_error, day05::press({Operation::Replace, 0, 9}, 10'000'000'000'000'000'000u));
    CHECK(day05::octalAsDecimal(01777777777777777777) == 1777777777777777777u); // 19 octal digits
    CHECK(!day05::octalAsDecimal(maxValue));        // 22 octal digits
    CHECK(!day05::octalAsDecimal(Value{1} << 60));  // "1" + 20 zeros: the place value itself must not wrap
    CHECK(!day05::octalAsDecimal(Value{1} << 60, day05::part2DisplayLimit));
    CHECK_THROWS(std::overflow_error, day05::press({Operation::Octal}, maxValue));
    CHECK(day05::backspace(maxValue) == 1844674407370955161);
}

// ---- Parsing ----

std::vector<Button> parseText(const std::string& text) {
    std::istringstream stream(text);
    return day05::parseButtons(stream);
}

void testParsing() {
    const std::vector<Button> example = parseText("[9] [*9] [/2] [1->9] [oct] [bksp]\n");
    CHECK(example == (std::vector<Button>{{Operation::Append, 9},
                                          {Operation::Multiply, 9},
                                          {Operation::Divide, 2},
                                          {Operation::Replace, 1, 9},
                                          {Operation::Octal},
                                          {Operation::Backspace}}));

    // Whitespace: tabs, CRLF, several lines, leading / trailing blanks, no trailing newline.
    CHECK(parseText("  [9]\t[*9]\r\n\r\n[/2]  [1->9]\n[oct]\n\n[bksp]") == example);

    // Multi-digit operands and zero operands.
    CHECK(parseText("[123] [*45] [/678] [0] [*0] [0->0]") ==
          (std::vector<Button>{{Operation::Append, 123},
                               {Operation::Multiply, 45},
                               {Operation::Divide, 678},
                               {Operation::Append, 0},
                               {Operation::Multiply, 0},
                               {Operation::Replace, 0, 0}}));
    CHECK(parseText("[18446744073709551615]").front().operand == maxValue);
    CHECK(parseText("[/18446744073709551615]").front().operand == maxValue);

    // Malformed tokens.
    for (const char* text : {"", "   \n\t", "9", "[9", "9]", "[]", "[ ]", "[9]x", "x[9]", "[9][*9]", "[[9]]",
                             "[OCT]", "[octal]", "[bk sp]", "[+5]", "[-5]", "[*]", "[/]", "[*-1]", "[5*]",
                             "[1.5]", "[1e3]", "[oct] [9] junk"}) {
        CHECK_THROWS(std::invalid_argument, parseText(text));
    }
    // Invalid operands.
    for (const char* text : {"[/0]", "[/00]", "[007]", "[*05]", "[18446744073709551616]",
                             "[*99999999999999999999]", "[12->3]", "[1->23]", "[->9]", "[1->]", "[a->b]",
                             "[1-9]", "[1>9]", "[1=>9]", "[1->9->2]"}) {
        CHECK_THROWS(std::invalid_argument, parseText(text));
    }
    // "[1 ->9]" splits into two malformed tokens.
    CHECK_THROWS(std::invalid_argument, parseText("[1 ->9]"));
}

// ---- Reference: exhaustive enumeration of every sequence of 0..maxPresses presses ----

void enumerateSequences(const std::vector<Button>& buttons, Value value, std::size_t pressesLeft,
                        std::set<Value>& reached) {
    reached.insert(value);
    if (pressesLeft == 0) {
        return;
    }
    for (const Button& button : buttons) {
        enumerateSequences(buttons, day05::press(button, value), pressesLeft - 1, reached);
    }
}

std::set<Value> referenceReachable(const std::vector<Button>& buttons, std::size_t maxPresses) {
    std::set<Value> reached;
    enumerateSequences(buttons, 0, maxPresses, reached);
    return reached;
}

std::set<Value> reachable(const std::vector<Button>& buttons, std::size_t maxPresses) {
    const day05::Exploration exploration = day05::explore(buttons, maxPresses);
    const std::set<Value> states(exploration.states.begin(), exploration.states.end());
    CHECK(states.size() == exploration.states.size()); // each value recorded once
    return states;
}

// ---- State exploration ----

void testExample() {
    const std::vector<Button> buttons = parseText("[9] [*9] [/2] [1->9] [oct] [bksp]");
    const std::set<Value> expected{0,  1,  2,   4,   5,   8,   9,   11,  13,  36,  40,
                                   49, 81, 89, 99, 119, 121, 143, 729, 819, 891, 999};
    const day05::Exploration exploration = day05::explore(buttons, day05::part1MaxPresses);
    CHECK(reachable(buttons, day05::part1MaxPresses) == expected);
    CHECK(referenceReachable(buttons, day05::part1MaxPresses) == expected);
    CHECK(day05::sumReachable(buttons, day05::part1MaxPresses) == 4268);
    CHECK(exploration.newStatesPerDepth == (std::vector<std::size_t>{1, 1, 4, 16}));
}

void testExploration() {
    const std::vector<Button> example = parseText("[9] [*9] [/2] [1->9] [oct] [bksp]");

    // Zero presses: only the starting value.
    CHECK(reachable(example, 0) == std::set<Value>{0});
    CHECK(day05::sumReachable(example, 0) == 0);
    CHECK(day05::explore(example, 0).newStatesPerDepth == std::vector<std::size_t>{1});

    // A single button, pressed repeatedly.
    CHECK(reachable(parseText("[7]"), 3) == (std::set<Value>{0, 7, 77, 777}));
    CHECK(day05::sumReachable(parseText("[7]"), 3) == 861);
    CHECK(reachable(parseText("[12]"), 2) == (std::set<Value>{0, 12, 1212}));

    // Buttons that never change the screen showing 0.
    CHECK(reachable(parseText("[*5] [/2] [bksp] [oct] [1->9] [0]"), 3) == std::set<Value>{0});
    // States left unchanged: [3->3] and [/1] are self-loops.
    CHECK(reachable(parseText("[3] [3->3] [/1]"), 3) == (std::set<Value>{0, 3, 33, 333}));
    CHECK(day05::explore(parseText("[3] [3->3] [/1]"), 3).newStatesPerDepth ==
          (std::vector<std::size_t>{1, 1, 1, 1}));

    // Different sequences reaching the same value: [4] and [2][*2] both give 4, counted once.
    CHECK(reachable(parseText("[2] [4] [*2]"), 2) == (std::set<Value>{0, 2, 4, 22, 24, 42, 44, 8}));
    CHECK(day05::sumReachable(parseText("[2] [4] [*2]"), 2) == 0 + 2 + 4 + 22 + 24 + 42 + 44 + 8);

    // Cycles: 5 -> 50 -> 5 via [0] and [bksp]; 3 -> 9 -> 3 via [3->9] and [9->3].
    CHECK(reachable(parseText("[5] [0] [bksp]"), 3) == (std::set<Value>{0, 5, 50, 55, 500, 505, 550, 555}));
    CHECK(reachable(parseText("[3] [3->9] [9->3]"), 3) == (std::set<Value>{0, 3, 9, 33, 93, 99, 333}));
    CHECK(day05::explore(parseText("[3] [3->9] [9->3]"), 3).newStatesPerDepth ==
          (std::vector<std::size_t>{1, 1, 2, 3}));

    // Button order does not matter.
    std::vector<Button> permuted = example;
    const auto byOperation = [](const Button& a, const Button& b) { return a.operation < b.operation; };
    std::sort(permuted.begin(), permuted.end(), byOperation); // the example has one button per operation
    int permutations = 0;
    do {
        ++permutations;
        CHECK(reachable(permuted, day05::part1MaxPresses) == reachable(example, day05::part1MaxPresses));
    } while (std::next_permutation(permuted.begin(), permuted.end(), byOperation));
    CHECK(permutations == 720);

    // Duplicate buttons do not change the result.
    std::vector<Button> doubled = example;
    doubled.insert(doubled.end(), example.begin(), example.end());
    CHECK(reachable(doubled, 3) == reachable(example, 3));

    // Raising the limit never removes reachable states.
    std::set<Value> previous;
    for (std::size_t presses = 0; presses <= 6; ++presses) {
        const std::set<Value> current = reachable(example, presses);
        CHECK(std::includes(current.begin(), current.end(), previous.begin(), previous.end()));
        CHECK(current == referenceReachable(example, presses));
        previous = current;
    }

    // Overflow surfaces as an error instead of a wrapped value.
    CHECK_THROWS(std::overflow_error, day05::explore(parseText("[9999999999] [*9999999999]"), 3));
}

// Small operands by default; with `largeOperands`, some operands far beyond the four-digit display.
Button randomButton(std::mt19937& generator, bool largeOperands = false) {
    constexpr Value large[] = {999, 9999, 10000, 123456, maxValue};
    const auto pick = [&](Value small) { return largeOperands && generator() % 5 == 0 ? large[generator() % 5] : small; };
    switch (generator() % 6) {
    case 0:
        return {Operation::Append, pick(generator() % 4 == 0 ? generator() % 100 : generator() % 10)};
    case 1:
        return {Operation::Multiply, pick(generator() % 10)};
    case 2:
        return {Operation::Divide, pick(1 + generator() % 9)};
    case 3:
        return {Operation::Replace, generator() % 10, generator() % 10};
    case 4:
        return {Operation::Octal};
    default:
        return {Operation::Backspace};
    }
}

void testAgainstReference() {
    std::mt19937 generator(2026); // fixed seed: deterministic button sets
    for (int sample = 0; sample < 300; ++sample) {
        std::vector<Button> buttons(1 + generator() % 6);
        for (Button& button : buttons) {
            button = randomButton(generator);
        }
        for (std::size_t presses = 0; presses <= 5; ++presses) {
            const std::set<Value> expected = referenceReachable(buttons, presses);
            const day05::Exploration exploration = day05::explore(buttons, presses);
            CHECK(reachable(buttons, presses) == expected);
            CHECK(exploration.newStatesPerDepth.size() <= presses + 1); // trailing empty levels omitted
            Value expectedSum = 0;
            for (const Value value : expected) {
                expectedSum += value;
            }
            CHECK(day05::sumOfStates(exploration.states) == expectedSum);
        }
    }
}

// ---- Part 2: four-digit display, unlimited presses ----

constexpr Value display = day05::part2DisplayLimit;

// The display-limit examples, verified at compile time.
static_assert(day05::tryPress({Operation::Multiply, 2}, 4096, display) == 8192);
static_assert(!day05::tryPress({Operation::Multiply, 2}, 8192, display));
static_assert(day05::tryPress({Operation::Append, 9}, 999, display) == 9999);
static_assert(!day05::tryPress({Operation::Append, 9}, 9999, display));
static_assert(day05::tryPress({Operation::Octal}, 4095, display) == 7777);
static_assert(!day05::tryPress({Operation::Octal}, 4096, display)); // 10000 in octal

// Displayed value after a press: a rejected press leaves it unchanged.
Value displayStep(const Button& button, Value value, Value limit = display) {
    const std::optional<Value> next = day05::tryPress(button, value, limit);
    return next ? *next : value;
}

void testDisplayLimit() {
    // Multiplication, including operands whose product does not even fit in 64 bits.
    CHECK(displayStep({Operation::Multiply, 2}, 4096) == 8192);
    CHECK(displayStep({Operation::Multiply, 2}, 8192) == 8192);
    CHECK(displayStep({Operation::Multiply, 3}, 3333) == 9999);
    CHECK(displayStep({Operation::Multiply, 2}, 5000) == 5000);
    CHECK(displayStep({Operation::Multiply, maxValue}, 2) == 2);
    CHECK(displayStep({Operation::Multiply, maxValue / 2 + 1}, 2) == 2);
    CHECK(displayStep({Operation::Multiply, maxValue}, 0) == 0);
    CHECK(displayStep({Operation::Multiply, 0}, 9999) == 0);

    // Append, including operands far beyond the display and beyond 64-bit results.
    CHECK(displayStep({Operation::Append, 9}, 999) == 9999);
    CHECK(displayStep({Operation::Append, 9}, 9999) == 9999);
    CHECK(displayStep({Operation::Append, 9999}, 0) == 9999);
    CHECK(displayStep({Operation::Append, 10000}, 0) == 0);
    CHECK(displayStep({Operation::Append, maxValue}, 0) == 0);
    CHECK(displayStep({Operation::Append, maxValue}, 7) == 7);
    CHECK(displayStep({Operation::Append, 999}, 1) == 1999);
    CHECK(displayStep({Operation::Append, 999}, 10) == 10);
    CHECK(displayStep({Operation::Append, 0}, 999) == 9990);
    CHECK(displayStep({Operation::Append, 0}, 1000) == 1000);

    // Octal crossing the limit.
    CHECK(displayStep({Operation::Octal}, 4095) == 7777);
    CHECK(displayStep({Operation::Octal}, 4096) == 4096);
    CHECK(displayStep({Operation::Octal}, 7777) == 7777); // 17141
    CHECK(displayStep({Operation::Octal}, 2000) == 3720);
    CHECK(displayStep({Operation::Octal}, 0) == 0);

    // Replacement never lengthens a number; zero and leading zeros.
    CHECK(displayStep({Operation::Replace, 1, 9}, 1111) == 9999);
    CHECK(displayStep({Operation::Replace, 0, 9}, 0) == 9);
    CHECK(displayStep({Operation::Replace, 1, 0}, 1000) == 0);
    CHECK(displayStep({Operation::Replace, 1, 0}, 1011) == 0);
    CHECK(displayStep({Operation::Replace, 1, 0}, 1234) == 234);
    CHECK(displayStep({Operation::Replace, 5, 6}, 1234) == 1234);

    // Backspace and division never grow the value.
    CHECK(displayStep({Operation::Backspace}, 9999) == 999);
    CHECK(displayStep({Operation::Backspace}, 5) == 0);
    CHECK(displayStep({Operation::Backspace}, 0) == 0);
    CHECK(displayStep({Operation::Divide, 7}, 9999) == 1428);
    CHECK(displayStep({Operation::Divide, maxValue}, 9999) == 0);

    // Smaller limits (used for exhaustive validation).
    CHECK(!day05::append(1, 0, 9));
    CHECK(day05::append(1, 0, 10) == 10);
    CHECK(!day05::octalAsDecimal(8, 9));
    CHECK(day05::octalAsDecimal(8, 10) == 10);
    CHECK(!day05::replaceDigit(19, 1, 9, 50));
    CHECK(day05::replaceDigit(19, 9, 0, 50) == 10);
    CHECK(day05::append(0, 0, 0) == 0);
    CHECK(!day05::append(0, 1, 0));
    CHECK(day05::boundedMultiply(0, maxValue, 0) == 0);

    CHECK_THROWS(std::invalid_argument, day05::exploreDisplay(parseText("[9]"), 10000));
}

// ---- Independent reference: string-based digit operations, fixpoint iteration ----

// Value of a decimal string (leading zeros allowed), or std::nullopt when it exceeds `limit`.
// Compared as strings, so it shares nothing with the production integer bounds checks.
std::optional<Value> referenceFit(std::string digits, Value limit) {
    const std::size_t firstNonZero = digits.find_first_not_of('0');
    digits = firstNonZero == std::string::npos ? "0" : digits.substr(firstNonZero);
    const std::string limitDigits = std::to_string(limit);
    const bool tooLarge = digits.size() != limitDigits.size() ? digits.size() > limitDigits.size()
                                                              : digits > limitDigits;
    return tooLarge ? std::nullopt : std::optional<Value>(std::stoull(digits));
}

// Schoolbook product of two decimal strings (exact, no 64-bit arithmetic).
std::string referenceMultiply(const std::string& lhs, const std::string& rhs) {
    std::vector<unsigned> digits(lhs.size() + rhs.size(), 0);
    for (std::size_t i = lhs.size(); i-- > 0;) {
        for (std::size_t j = rhs.size(); j-- > 0;) {
            const unsigned sum = digits[i + j + 1] + static_cast<unsigned>(lhs[i] - '0') * (rhs[j] - '0');
            digits[i + j + 1] = sum % 10;
            digits[i + j] += sum / 10;
        }
    }
    std::string product;
    for (const unsigned digit : digits) {
        product += static_cast<char>('0' + digit);
    }
    return product;
}

std::optional<Value> referencePress(const Button& button, Value value, Value limit) {
    const std::string shown = std::to_string(value);
    const std::string operand = std::to_string(button.operand);
    switch (button.operation) {
    case Operation::Append:
        return referenceFit(value == 0 ? operand : shown + operand, limit);
    case Operation::Multiply:
        return referenceFit(referenceMultiply(shown, operand), limit);
    case Operation::Divide:
        return referenceFit(std::to_string(value / button.operand), limit);
    case Operation::Replace: {
        std::string replaced = shown;
        std::replace(replaced.begin(), replaced.end(), static_cast<char>('0' + button.operand),
                     static_cast<char>('0' + button.replacement));
        return referenceFit(replaced, limit);
    }
    case Operation::Octal: {
        char buffer[32];
        const char* end = std::to_chars(buffer, buffer + sizeof buffer, value, 8).ptr;
        return referenceFit(std::string(buffer, static_cast<std::size_t>(end - buffer)), limit);
    }
    case Operation::Backspace:
        return referenceFit(shown.size() == 1 ? "0" : shown.substr(0, shown.size() - 1), limit);
    }
    return std::nullopt;
}

// Repeatedly applies every button to every value found so far until the set stops changing.
// Round k adds exactly the values first reachable with k presses, so it also yields minimum press counts.
std::map<Value, std::size_t> referenceDistances(const std::vector<Button>& buttons, Value limit) {
    std::map<Value, std::size_t> distance{{0, 0}};
    for (std::size_t round = 1;; ++round) {
        std::set<Value> added;
        for (const auto& entry : distance) {
            for (const Button& button : buttons) {
                const std::optional<Value> next = referencePress(button, entry.first, limit);
                const Value shown = next ? *next : entry.first;
                if (!distance.contains(shown)) {
                    added.insert(shown);
                }
            }
        }
        if (added.empty()) {
            return distance;
        }
        for (const Value value : added) {
            distance.emplace(value, round);
        }
    }
}

// BFS depth of every discovered value, from the per-level slices of `states`.
std::map<Value, std::size_t> depthsOf(const day05::Exploration& exploration) {
    std::map<Value, std::size_t> depths;
    std::size_t index = 0;
    for (std::size_t depth = 0; depth < exploration.newStatesPerDepth.size(); ++depth) {
        CHECK(exploration.newStatesPerDepth[depth] > 0);
        for (std::size_t n = 0; n < exploration.newStatesPerDepth[depth]; ++n) {
            depths.emplace(exploration.states.at(index++), depth);
        }
    }
    CHECK(index == exploration.states.size());
    CHECK(depths.size() == exploration.states.size()); // each value recorded once
    return depths;
}

std::set<Value> displayReachable(const std::vector<Button>& buttons, Value limit = display) {
    const day05::Exploration exploration = day05::exploreDisplay(buttons, limit);
    return {exploration.states.begin(), exploration.states.end()};
}

// Full cross-check of one button set: reachable set, minimum press counts, range, closure, determinism.
void checkDisplayExploration(const std::vector<Button>& buttons, Value limit) {
    const day05::Exploration exploration = day05::exploreDisplay(buttons, limit);
    const std::map<Value, std::size_t> depths = depthsOf(exploration);
    CHECK(depths == referenceDistances(buttons, limit));
    CHECK(!exploration.states.empty() && exploration.states.front() == 0);

    Value expectedSum = 0;
    for (const auto& [value, depth] : depths) {
        CHECK(value <= limit);
        expectedSum += value;
        for (const Button& button : buttons) {
            const std::optional<Value> next = day05::tryPress(button, value, limit);
            CHECK(next == referencePress(button, value, limit));
            CHECK(depths.contains(next ? *next : value)); // closed, including rejected presses
        }
    }
    CHECK(day05::sumReachableOnDisplay(buttons, limit) == expectedSum);

    const day05::Exploration again = day05::exploreDisplay(buttons, limit);
    CHECK(again.states == exploration.states);
    CHECK(again.newStatesPerDepth == exploration.newStatesPerDepth);
}

void testOperationsAgainstReference() {
    std::vector<Button> buttons{{Operation::Octal}, {Operation::Backspace}};
    for (Value from = 0; from <= 9; ++from) {
        for (Value to = 0; to <= 9; ++to) {
            buttons.push_back({Operation::Replace, from, to});
        }
    }
    for (const Value operand : {Value{0}, Value{1}, Value{9}, Value{10}, Value{99}, Value{999}, Value{9999},
                                Value{10000}, Value{123456789}, maxValue}) {
        buttons.push_back({Operation::Append, operand});
        buttons.push_back({Operation::Multiply, operand});
        if (operand != 0) {
            buttons.push_back({Operation::Divide, operand});
        }
    }
    // Exploration only ever presses buttons on values within the limit.
    for (const Value limit : {display, Value{500}, Value{7}, Value{0}}) {
        for (Value value = 0; value <= limit; ++value) {
            for (const Button& button : buttons) {
                CHECK(day05::tryPress(button, value, limit) == referencePress(button, value, limit));
            }
        }
    }
}

void testPart2Example() {
    const std::vector<Button> buttons = parseText("[9] [*9] [/2] [1->9] [oct] [bksp]");
    CHECK(day05::sumReachable(buttons, day05::part1MaxPresses) == 4268);
    CHECK(day05::sumReachableOnDisplay(buttons) == 35332647);
    checkDisplayExploration(buttons, display);
}

void testPart2Exploration() {
    // Nothing but 0 is reachable.
    for (const char* text : {"[*5] [/2] [bksp] [oct] [1->9] [0]", "[10000] [*2]", "[18446744073709551615]"}) {
        CHECK(displayReachable(parseText(text)) == std::set<Value>{0});
        CHECK(day05::exploreDisplay(parseText(text)).newStatesPerDepth == std::vector<std::size_t>{1});
    }

    // Self-loops ([3->3], [/1]) and the limit itself: 3333 is the end of the chain, 33333 is rejected.
    CHECK(displayReachable(parseText("[3] [3->3] [/1]")) == (std::set<Value>{0, 3, 33, 333, 3333}));
    CHECK(day05::exploreDisplay(parseText("[3] [3->3] [/1]")).newStatesPerDepth ==
          (std::vector<std::size_t>{1, 1, 1, 1, 1}));
    CHECK(displayReachable(parseText("[9]")) == (std::set<Value>{0, 9, 99, 999, 9999}));
    CHECK(displayReachable(parseText("[3333] [*3]")) == (std::set<Value>{0, 3333, 9999}));

    // Results beyond 9999 leave the display unchanged: 8192*2, oct(4096) = 10000, oct(8192) = 20000.
    CHECK(displayReachable(parseText("[4096] [*2] [oct]")) == (std::set<Value>{0, 4096, 8192}));
    CHECK(displayReachable(parseText("[5000] [*2]")) == (std::set<Value>{0, 5000}));

    // Cycles: 5 <-> 50 via [0] and [bksp]; 3 <-> 9 via the replacements.
    const std::set<Value> fives = displayReachable(parseText("[5] [0] [bksp]"));
    CHECK(fives.size() == 16); // 0 plus 1 + 2 + 4 + 8 digit strings over {5, 0} starting with 5
    CHECK(fives.contains(5050) && fives.contains(5000) && fives.contains(5555) && fives.contains(500) && !fives.contains(50505));
    checkDisplayExploration(parseText("[5] [0] [bksp]"), display);
    checkDisplayExploration(parseText("[3] [3->9] [9->3]"), display);

    // Different sequences reaching the same value: [4] and [2][*2] both give 4.
    const std::map<Value, std::size_t> depths = depthsOf(day05::exploreDisplay(parseText("[2] [4] [*2]")));
    CHECK(depths.at(4) == 1 && depths.at(8) == 2 && depths.at(16) == 3);
    checkDisplayExploration(parseText("[2] [4] [*2]"), display);

    // Duplicate buttons and button order change nothing.
    const std::vector<Button> example = parseText("[9] [*9] [/2] [1->9] [oct] [bksp]");
    const std::set<Value> expected = displayReachable(example);
    std::vector<Button> doubled = example;
    doubled.insert(doubled.end(), example.begin(), example.end());
    CHECK(displayReachable(doubled) == expected);

    std::vector<Button> permuted = example;
    const auto byOperation = [](const Button& a, const Button& b) { return a.operation < b.operation; };
    std::sort(permuted.begin(), permuted.end(), byOperation);
    int permutations = 0;
    do {
        ++permutations;
        CHECK(displayReachable(permuted) == expected);
        CHECK(day05::sumReachableOnDisplay(permuted) == 35332647);
    } while (std::next_permutation(permuted.begin(), permuted.end(), byOperation));
    CHECK(permutations == 720);
}

void testPart2Generated() {
    std::mt19937 generator(5); // fixed seed: deterministic button sets
    for (const Value limit : {Value{0}, Value{1}, Value{9}, Value{10}, Value{99}, Value{100}, Value{777}, Value{1000},
                              display}) {
        const int samples = limit == display ? 10 : 60;
        for (int sample = 0; sample < samples; ++sample) {
            std::vector<Button> buttons(1 + generator() % 6);
            for (Button& button : buttons) {
                button = randomButton(generator, true);
            }
            checkDisplayExploration(buttons, limit);

            // Adding a button never removes reachable values.
            const std::set<Value> before = displayReachable(buttons, limit);
            buttons.push_back(randomButton(generator, true));
            const std::set<Value> after = displayReachable(buttons, limit);
            CHECK(std::includes(after.begin(), after.end(), before.begin(), before.end()));

            // Order independence.
            std::shuffle(buttons.begin(), buttons.end(), generator);
            CHECK(displayReachable(buttons, limit) == after);
        }
    }
}

} // namespace

int main() {
    testOperationsAtLimits();
    testParsing();
    testExample();
    testExploration();
    testAgainstReference();
    testDisplayLimit();
    testOperationsAgainstReference();
    testPart2Example();
    testPart2Exploration();
    testPart2Generated();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day05 tests passed\n";
    return EXIT_SUCCESS;
}
