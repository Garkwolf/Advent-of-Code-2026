#include "day11.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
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

using day11::Condition;
using day11::Instruction;
using day11::Operation;
using day11::Value;

constexpr Value minV = std::numeric_limits<Value>::min();
constexpr Value maxV = std::numeric_limits<Value>::max();

constexpr std::string_view example = "acc = acc + 48 if acc < 460\n"
                                     "acc = 1538 - acc\n"
                                     "acc = 2109 - acc if acc > 1055\n"
                                     "acc = acc + 513\n"
                                     "acc = acc + -8 if acc > 1554\n"
                                     "acc = 3937 - acc\n"
                                     "acc = 4773 - acc if acc > 2385\n"
                                     "acc = acc + 1 if acc > 2380\n"
                                     "acc = 4765 - acc if acc < 2382\n"
                                     "acc = acc + -1 if acc < 2384\n"
                                     "acc = 4769 - acc if acc < 2385\n"
                                     "acc = acc + -359\n";

// ---- Compile-time checks ----

// Checked addition at the exact boundaries.
static_assert(day11::checkedAdd(maxV - 1, 1) == maxV);
static_assert(!day11::checkedAdd(maxV, 1));
static_assert(day11::checkedAdd(minV + 1, -1) == minV);
static_assert(!day11::checkedAdd(minV, -1));
static_assert(day11::checkedAdd(minV, maxV) == -1);
static_assert(day11::checkedAdd(maxV, minV) == -1);
static_assert(!day11::checkedAdd(maxV, maxV));
static_assert(!day11::checkedAdd(minV, minV));
static_assert(day11::checkedAdd(minV, 0) == minV);
static_assert(day11::checkedAdd(maxV, 0) == maxV);
// Checked subtraction at the exact boundaries (0 - min must fail, not negate).
static_assert(day11::checkedSubtract(-1, maxV) == minV);
static_assert(!day11::checkedSubtract(-2, maxV));
static_assert(day11::checkedSubtract(-1, minV) == maxV);
static_assert(!day11::checkedSubtract(0, minV));
static_assert(day11::checkedSubtract(minV, 0) == minV);
static_assert(!day11::checkedSubtract(minV, 1));
static_assert(day11::checkedSubtract(maxV, 0) == maxV);
static_assert(!day11::checkedSubtract(maxV, -1));
static_assert(day11::checkedSubtract(maxV, maxV) == 0);
static_assert(day11::checkedSubtract(minV, minV) == 0);
static_assert(!day11::checkedSubtract(maxV, minV));
static_assert(!day11::checkedSubtract(minV, maxV));
// Strict conditions; a false condition skips even an overflowing operation.
static_assert(day11::conditionHolds(Instruction{0, 5, Operation::add, Condition::less}, 4));
static_assert(!day11::conditionHolds(Instruction{0, 5, Operation::add, Condition::less}, 5));
static_assert(!day11::conditionHolds(Instruction{0, 5, Operation::add, Condition::greater}, 5));
static_assert(day11::conditionHolds(Instruction{0, 5, Operation::add, Condition::greater}, 6));
static_assert(day11::step(Instruction{1, 0, Operation::add, Condition::less}, maxV) == maxV);
static_assert(!day11::step(Instruction{1, 0, Operation::add, Condition::greater}, maxV));
static_assert(day11::step(Instruction{0, 0, Operation::subtractFrom, Condition::greater}, minV) == minV);
static_assert(!day11::step(Instruction{0, 0, Operation::subtractFrom, Condition::always}, minV));
// Parsing.
static_assert(day11::parseValue("9223372036854775807") == maxV);
static_assert(day11::parseValue("-9223372036854775808") == minV);
static_assert(day11::parseValue("0") == 0);
static_assert(day11::parseValue("-1") == -1);
static_assert(day11::parseInstruction("acc = acc + -8 if acc > 1554") ==
              Instruction{-8, 1554, Operation::add, Condition::greater});
static_assert(day11::parseInstruction("acc = 1538 - acc") == Instruction{1538, 0, Operation::subtractFrom, Condition::always});
static_assert(day11::parseInstruction("acc = -5 - acc if acc < -7") ==
              Instruction{-5, -7, Operation::subtractFrom, Condition::less});
// The official example.
static_assert(day11::parseProgram(example).size() == 12);
static_assert(day11::part1(day11::parseProgram(example)) == 3545);
static_assert(day11::run(day11::parseProgram(example), 2026) == 3545);

// ---- Helpers ----

std::string render(const Instruction& instruction) {
    std::string text = "acc = ";
    if (instruction.operation == Operation::add) {
        text += "acc + " + std::to_string(instruction.operand);
    } else {
        text += std::to_string(instruction.operand) + " - acc";
    }
    if (instruction.condition == Condition::less) {
        text += " if acc < " + std::to_string(instruction.threshold);
    } else if (instruction.condition == Condition::greater) {
        text += " if acc > " + std::to_string(instruction.threshold);
    }
    return text;
}

Value runText(std::string_view text, Value initial) {
    return day11::run(day11::parseProgram(text), initial);
}

// The (1-based) instruction reported by an overflow, or 0 if the program completes.
std::size_t overflowAt(std::string_view text, Value initial) {
    const std::vector<Instruction> program = day11::parseProgram(text);
    try {
        (void)day11::run(program, initial);
    } catch (const std::overflow_error& error) {
        const std::string message = error.what();
        const std::size_t colon = message.find(':');
        if (!message.starts_with("instruction ") || colon == std::string::npos) {
            return static_cast<std::size_t>(-1);
        }
        return std::stoull(message.substr(12, colon - 12));
    }
    return 0;
}

// ---- Independent reference interpreter ----
// Works on the program text with its own tokenizer, and detects overflow after the fact from the
// wrapped two's-complement result (C++20 defines the unsigned-to-signed conversion), unlike the
// production code, which compares against precomputed bounds before forming any result.

struct Reference {
    bool overflow = false;
    std::size_t failedInstruction = 0; // 1-based, when overflow
    Value acc = 0;                     // final value, or the value before the failing instruction
    std::size_t executed = 0;          // instructions whose condition held
    std::size_t skippedOverflows = 0;  // skipped instructions that would have overflowed
    std::size_t thresholdTies = 0;     // conditions tested with acc == threshold
};

struct WrapResult {
    Value value;
    bool overflow;
};

WrapResult wrapAdd(Value a, Value b) {
    const auto value = static_cast<Value>(static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b));
    return {value, (a < 0) == (b < 0) && (value < 0) != (a < 0)};
}

WrapResult wrapSubtract(Value a, Value b) {
    const auto value = static_cast<Value>(static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b));
    return {value, (a < 0) != (b < 0) && (value < 0) != (a < 0)};
}

Reference referenceRun(const std::string& text, Value initial) {
    Reference result;
    result.acc = initial;
    std::istringstream lines(text);
    std::string line;
    std::size_t number = 0;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        ++number;
        std::istringstream words(line);
        std::vector<std::string> w;
        for (std::string word; words >> word;) {
            w.push_back(word);
        }
        // acc = A B C [if acc OP Y]
        const bool add = w[2] == "acc";
        const Value x = std::stoll(add ? w[4] : w[2]);
        bool holds = true;
        if (w.size() == 9) {
            const Value y = std::stoll(w[8]);
            result.thresholdTies += result.acc == y ? 1 : 0;
            holds = w[7] == "<" ? result.acc < y : result.acc > y;
        }
        const WrapResult next = add ? wrapAdd(result.acc, x) : wrapSubtract(x, result.acc);
        if (!holds) {
            result.skippedOverflows += next.overflow ? 1 : 0;
            continue;
        }
        if (next.overflow) {
            result.overflow = true;
            result.failedInstruction = number;
            return result;
        }
        ++result.executed;
        result.acc = next.value;
    }
    return result;
}

// ---- Tests ----


void testExample() {
    const std::vector<Instruction> program = day11::parseProgram(example);
    CHECK(program.size() == 12);
    CHECK(day11::part1(program) == 3545);
    CHECK(program[0] == (Instruction{48, 460, Operation::add, Condition::less}));
    CHECK(program[1] == (Instruction{1538, 0, Operation::subtractFrom, Condition::always}));
    CHECK(program[4] == (Instruction{-8, 1554, Operation::add, Condition::greater}));
    CHECK(program[11] == (Instruction{-359, 0, Operation::add, Condition::always}));
    // Accumulator after each prefix, worked out by hand from the statement.
    const Value trace[] = {2026, 2026, -488, -488, 25, 25, 3912, 861, 861, 3904, 3904, 3904, 3545};
    for (std::size_t n = 0; n <= program.size(); ++n) {
        CHECK(day11::run(std::span<const Instruction>(program).first(n), 2026) == trace[n]);
    }
    const Reference reference = referenceRun(std::string(example), 2026);
    CHECK(!reference.overflow && reference.acc == 3545 && reference.executed == 6); // lines 2, 4, 6, 7, 9, 12
    // The interpreter takes any initial value.
    CHECK(day11::run(program, 0) == runText(example, 0));
    CHECK(day11::run(program, 0) == referenceRun(std::string(example), 0).acc);
    CHECK(day11::run(std::span<const Instruction>(), -17) == -17); // empty program
}

void testOperationsAndConditions() {
    // Hand-computed single instructions: below, at and above each threshold.
    CHECK(runText("acc = acc + 5 if acc < 3", 2) == 7);
    CHECK(runText("acc = acc + 5 if acc < 3", 3) == 3);
    CHECK(runText("acc = acc + 5 if acc < 3", 4) == 4);
    CHECK(runText("acc = acc + 5 if acc > 3", 2) == 2);
    CHECK(runText("acc = acc + 5 if acc > 3", 3) == 3);
    CHECK(runText("acc = acc + 5 if acc > 3", 4) == 9);
    CHECK(runText("acc = 10 - acc if acc > -2", -1) == 11);
    CHECK(runText("acc = 10 - acc if acc > -2", -2) == -2);
    CHECK(runText("acc = 10 - acc if acc > -2", -3) == -3);
    CHECK(runText("acc = 10 - acc if acc < -2", -3) == 13);
    CHECK(runText("acc = 10 - acc if acc < -2", -2) == -2);
    CHECK(runText("acc = -4 - acc", -9) == 5);
    CHECK(runText("acc = -4 - acc", 9) == -13);
    CHECK(runText("acc = acc + -6", -1) == -7);
    CHECK(runText("acc = acc + 0", -1) == -1);
    CHECK(runText("acc = 0 - acc", 5) == -5);
    CHECK(runText("acc = 0 - acc", 0) == 0);
    CHECK(runText("acc = acc + 0 if acc > 0", 1) == 1);
    CHECK(runText("acc = acc + -3 if acc < 0", 0) == 0);
    CHECK(runText("acc = acc + -3 if acc < 0", -1) == -4);
    CHECK(runText("acc = acc + 7 if acc > -5", -6) == -6);
    CHECK(runText("acc = acc + 7 if acc > -5", -4) == 3);

    // Every operation x condition x operand sign, with the accumulator below, at and above the
    // threshold; the text round-trips through the parser.
    int cases = 0;
    for (const Operation operation : {Operation::add, Operation::subtractFrom}) {
        for (const Condition condition : {Condition::always, Condition::less, Condition::greater}) {
            for (const Value operand : {Value{-7}, Value{0}, Value{7}}) {
                for (const Value threshold : {Value{-3}, Value{0}, Value{4}}) {
                    const Instruction instruction{operand, condition == Condition::always ? 0 : threshold, operation,
                                                  condition};
                    const std::string text = render(instruction);
                    CHECK(day11::parseInstruction(text) == instruction);
                    for (const Value acc : {Value{-10}, threshold - 1, threshold, threshold + 1, Value{10}}) {
                        const bool holds = condition == Condition::always ||
                                           (condition == Condition::less && acc < threshold) ||
                                           (condition == Condition::greater && acc > threshold);
                        const Value applied = operation == Operation::add ? acc + operand : operand - acc;
                        const Value expected = holds ? applied : acc;
                        CHECK(day11::step(instruction, acc) == expected);
                        CHECK(runText(text, acc) == expected);
                        CHECK(referenceRun(text, acc).acc == expected);
                        ++cases;
                    }
                }
            }
        }
    }
    CHECK(cases == 2 * 3 * 3 * 3 * 5);
}

void testSequences() {
    // Each condition sees the accumulator left by the previous instruction.
    const std::string_view chain = "acc = acc + 10 if acc < 5\n"
                                   "acc = acc + 100 if acc < 5\n"
                                   "acc = 1 - acc if acc > 12\n";
    CHECK(runText(chain, 0) == 10);       // 0 -> 10 -> 10 (10 is not < 5) -> 10 (10 is not > 12)
    CHECK(runText(chain, 3) == -12);      // 3 -> 13 -> 13 -> -12
    CHECK(runText(chain, 4) == -13);      // 4 -> 14 -> 14 -> -13
    CHECK(runText(chain, 5) == 5);        // nothing fires
    CHECK(runText(chain, 13) == -12);     // only the last fires
    CHECK(runText(chain, -100) == 10);    // -100 -> -90 -> 10 -> 10 (10 is not > 12)
    CHECK(runText(chain, -2026) == -1916); // -2016 -> -1916 -> -1916
    // The condition is tested before the operation of the same instruction.
    CHECK(runText("acc = 20 - acc if acc < 10", 4) == 16);
    CHECK(runText("acc = acc + 1 if acc > 4", 4) == 4);
    // Consecutive conditionals toggling around one threshold.
    const std::string_view toggle = "acc = acc + 1 if acc < 0\n"
                                    "acc = acc + 1 if acc < 0\n"
                                    "acc = acc + -1 if acc > 0\n"
                                    "acc = 1 - acc if acc < 1\n"
                                    "acc = 1 - acc if acc < 1\n";
    CHECK(runText(toggle, -2) == 1); // -1, 0, 0, 1, 1
    CHECK(runText(toggle, -1) == 1); // 0, 0, 0, 1, 1
    CHECK(runText(toggle, 1) == 1);  // 1, 1, 0, 1, 1
    CHECK(runText(toggle, 5) == 4);  // 5, 5, 4, 4, 4
    CHECK(runText(toggle, -5) == 4); // -4, -3, -3, 4, 4
}

void testOverflow() {
    const std::string maxText = std::to_string(maxV);
    const std::string minText = std::to_string(minV);
    // Exact boundaries reached without overflow.
    CHECK(runText("acc = acc + " + maxText, 0) == maxV);
    CHECK(runText("acc = acc + " + minText, 0) == minV);
    CHECK(runText("acc = acc + " + minText, maxV) == -1);
    CHECK(runText("acc = acc + " + maxText, minV) == -1);
    CHECK(runText("acc = acc + 1", maxV - 1) == maxV);
    CHECK(runText("acc = acc + -1", minV + 1) == minV);
    CHECK(runText("acc = -1 - acc", minV) == maxV);
    CHECK(runText("acc = -1 - acc", maxV) == minV);
    CHECK(runText("acc = " + minText + " - acc", 0) == minV);
    CHECK(runText("acc = " + minText + " - acc", -1) == minV + 1);
    CHECK(runText("acc = " + minText + " - acc", minV) == 0);
    CHECK(runText("acc = " + maxText + " - acc", 0) == maxV);
    CHECK(runText("acc = " + maxText + " - acc", maxV) == 0);
    CHECK(runText("acc = 0 - acc", maxV) == -maxV);
    // One past each boundary.
    CHECK(overflowAt("acc = acc + 1", maxV) == 1);
    CHECK(overflowAt("acc = acc + -1", minV) == 1);
    CHECK(overflowAt("acc = acc + " + maxText, 1) == 1);
    CHECK(overflowAt("acc = acc + " + minText, -1) == 1);
    CHECK(overflowAt("acc = acc + " + maxText, maxV) == 1);
    CHECK(overflowAt("acc = acc + " + minText, minV) == 1);
    CHECK(overflowAt("acc = 0 - acc", minV) == 1);  // would need -min
    CHECK(overflowAt("acc = -2 - acc", maxV) == 1);
    CHECK(overflowAt("acc = " + minText + " - acc", 1) == 1);
    CHECK(overflowAt("acc = " + maxText + " - acc", -1) == 1);
    CHECK(overflowAt("acc = " + maxText + " - acc", minV) == 1);
    CHECK(overflowAt("acc = " + minText + " - acc", maxV) == 1);
    CHECK_THROWS(std::overflow_error, runText("acc = acc + 1", maxV));
    // The failing instruction is reported, after earlier ones succeeded.
    CHECK(overflowAt("acc = acc + 1\nacc = acc + " + maxText + "\nacc = acc + 1\n", 0) == 2);
    CHECK(overflowAt("acc = acc + 1\nacc = acc + 1\nacc = acc + " + maxText + "\n", -1) == 3);
    CHECK(overflowAt("acc = acc + 1\nacc = acc + 1\nacc = acc + " + maxText + "\n", -2) == 0);
    // Skipped operations that would overflow if executed.
    CHECK(runText("acc = acc + 1 if acc < 0", maxV) == maxV);
    CHECK(runText("acc = acc + -1 if acc > 0", minV) == minV);
    CHECK(runText("acc = 0 - acc if acc > -1", minV) == minV);
    CHECK(runText("acc = acc + -1 if acc > " + minText, minV) == minV);
    CHECK(runText("acc = acc + 1 if acc < " + maxText, maxV) == maxV);
    CHECK(runText("acc = acc + " + maxText + " if acc < 1", 1) == 1);
    CHECK(runText("acc = 0 - acc if acc > -1\n"
                  "acc = acc + -1 if acc > " + minText + "\n"
                  "acc = acc + 1\n",
                  minV) == minV + 1);
    CHECK(runText("acc = acc + 1 if acc < " + maxText + "\n"
                  "acc = -2 - acc if acc < 0\n"
                  "acc = acc + -1\n",
                  maxV) == maxV - 1);
    // Thresholds at the extremes.
    CHECK(runText("acc = acc + 1 if acc < " + minText, minV) == minV);
    CHECK(runText("acc = acc + -1 if acc > " + maxText, maxV) == maxV);
    CHECK(runText("acc = acc + 1 if acc > " + minText, minV + 1) == minV + 2);
    CHECK(runText("acc = acc + -1 if acc < " + maxText, maxV - 1) == maxV - 2);
    // The error message names the instruction and the accumulator.
    CHECK(runText("acc = acc + 1\nacc = 0 - acc if acc < 0\n", maxV - 1) == maxV); // second is skipped
    try {
        (void)runText("acc = acc + -1\nacc = 0 - acc if acc < 0\n", minV + 1);
        check(false, "overflow expected", __LINE__);
    } catch (const std::overflow_error& error) {
        CHECK(std::string(error.what()) == "instruction 2: the result for acc = " + minText +
                                               " does not fit in a signed 64-bit accumulator");
    }
}

void testNumbers() {
    CHECK(day11::parseValue("9223372036854775807") == maxV);
    CHECK(day11::parseValue("9223372036854775806") == maxV - 1);
    CHECK(day11::parseValue("-9223372036854775808") == minV);
    CHECK(day11::parseValue("-9223372036854775807") == minV + 1);
    CHECK(day11::parseValue("922337203685477580") == maxV / 10);
    CHECK(day11::parseValue("-922337203685477580") == minV / 10);
    CHECK(day11::parseValue("10") == 10);
    CHECK(day11::parseValue("-10") == -10);
    for (const char* text : {"9223372036854775808", "9223372036854775809", "9223372036854775810",
                             "-9223372036854775809", "-9223372036854775810", "18446744073709551615",
                             "18446744073709551616", "-18446744073709551616", "92233720368547758070",
                             "1000000000000000000000000000000000000000"}) {
        CHECK_THROWS(std::out_of_range, day11::parseValue(text));
    }
    for (const char* text : {"", "-", "+5", "+0", "05", "00", "-0", "-00", "-05", "--5", "5-", "1a", "a1", " 5", "5 ",
                             "5.0", "1e3", "0x10", "\xEF\xBC\x95" /* fullwidth 5 */}) {
        CHECK_THROWS(std::invalid_argument, day11::parseValue(text));
    }
    // Every power of ten and its neighbours up to 10^18 round-trips.
    Value power = 1;
    for (int exponent = 0; exponent <= 18; ++exponent) {
        for (const Value value : {power - 1, power, power + 1, -power + 1, -power, -power - 1}) {
            CHECK(day11::parseValue(std::to_string(value)) == value);
        }
        if (exponent < 18) {
            power *= 10;
        }
    }
}

void testParsing() {
    // Every form, with negative values everywhere.
    CHECK(day11::parseInstruction("acc = acc + 3") == (Instruction{3, 0, Operation::add, Condition::always}));
    CHECK(day11::parseInstruction("acc = acc + -3 if acc < -4") == (Instruction{-3, -4, Operation::add, Condition::less}));
    CHECK(day11::parseInstruction("acc = acc + 0 if acc > 0") == (Instruction{0, 0, Operation::add, Condition::greater}));
    CHECK(day11::parseInstruction("acc = -3 - acc") == (Instruction{-3, 0, Operation::subtractFrom, Condition::always}));
    CHECK(day11::parseInstruction("acc = 3 - acc if acc < 4") == (Instruction{3, 4, Operation::subtractFrom, Condition::less}));
    CHECK(day11::parseInstruction("acc = 0 - acc if acc > -9223372036854775808") ==
          (Instruction{0, minV, Operation::subtractFrom, Condition::greater}));
    CHECK(day11::parseInstruction("acc = -9223372036854775808 - acc if acc < 9223372036854775807") ==
          (Instruction{minV, maxV, Operation::subtractFrom, Condition::less}));

    // Line endings: LF, CRLF, mixed, with and without a final newline.
    const std::vector<Instruction> expected{{1, 0, Operation::add, Condition::always},
                                            {2, -3, Operation::subtractFrom, Condition::greater},
                                            {-4, 5, Operation::add, Condition::less}};
    for (const std::string_view text : {"acc = acc + 1\nacc = 2 - acc if acc > -3\nacc = acc + -4 if acc < 5\n",
                                        "acc = acc + 1\nacc = 2 - acc if acc > -3\nacc = acc + -4 if acc < 5",
                                        "acc = acc + 1\r\nacc = 2 - acc if acc > -3\r\nacc = acc + -4 if acc < 5\r\n",
                                        "acc = acc + 1\r\nacc = 2 - acc if acc > -3\r\nacc = acc + -4 if acc < 5",
                                        "acc = acc + 1\r\nacc = 2 - acc if acc > -3\nacc = acc + -4 if acc < 5\r",
                                        "acc = acc + 1\nacc = 2 - acc if acc > -3\r\nacc = acc + -4 if acc < 5"}) {
        CHECK(day11::parseProgram(text) == expected);
        std::istringstream stream{std::string(text)};
        CHECK(day11::parseProgram(stream) == expected);
    }
    CHECK(day11::parseProgram("acc = acc + 1") == std::vector<Instruction>{expected[0]});

    // Empty input and empty lines.
    for (const std::string_view text : {"", "\n", "\r\n", "\r", "acc = acc + 1\n\nacc = acc + 2\n", "acc = acc + 1\n\n",
                                        "acc = acc + 1\r\n\r\n", "\nacc = acc + 1\n", "acc = acc + 1\n \n",
                                        "acc = acc + 1\r\r\n", "acc = acc + 1\n\r"}) {
        CHECK_THROWS(std::invalid_argument, day11::parseProgram(text));
    }
    std::istringstream empty;
    CHECK_THROWS(std::invalid_argument, day11::parseProgram(empty));

    // Malformed operations and conditions.
    for (const std::string_view text : std::initializer_list<std::string_view>
         {"acc = acc - 5", "acc = acc + 5 - acc", "acc = acc * 5", "acc = 5 + acc", "acc = acc + acc", "acc=acc+5",
          "acc = acc +5", "acc = acc+ 5", "acc =  acc + 5", "acc  = acc + 5", " acc = acc + 5", "acc = acc + 5 ",
          "acc = acc + 5\t", "\tacc = acc + 5", "ACC = acc + 5", "acc = ACC + 5", "acc = acc + ", "acc = acc +",
          "acc = acc", "acc = 5", "acc = 5 -", "acc = 5 - ", "acc = 5 - ac", "acc = 5 - accc", "acc = 5 - acc - acc",
          "acc = 5 -acc", "acc = 5  - acc", "bcc = acc + 5", "acc = bcc + 5", "acc = 5 - bcc", "acc += 5", "acc",
          "acc = acc + 5 if acc <= 3", "acc = acc + 5 if acc >= 3", "acc = acc + 5 if acc == 3",
          "acc = acc + 5 if acc != 3", "acc = acc + 5 if acc = 3", "acc = acc + 5 if acc < ", "acc = acc + 5 if acc <",
          "acc = acc + 5 if acc", "acc = acc + 5 if", "acc = acc + 5 if acc < 3 if acc > 1", "acc = acc + 5 if acc < 3 ",
          "acc = acc + 5 if acc<3", "acc = acc + 5 if acc <3", "acc = acc + 5 if acc  < 3", "acc = acc + 5  if acc < 3",
          "acc = acc + 5 if 3 > acc", "acc = acc + 5 if x < 3", "acc = acc + 5 iff acc < 3", "acc = acc + 5 when acc < 3",
          "acc = acc + 5 if acc < 3x", "acc = acc + 5 if acc < acc", "acc = acc + 5 if acc < +3",
          "acc = acc + 5 if acc < 007", "acc = acc + 5 if acc < -0", "acc = acc + 5 if acc < 3 - acc", "acc = acc + +5",
          "acc = acc + 05", "acc = acc + -0", "acc = acc + -", "acc = acc + --5", "acc = acc + 5.0", "acc = acc + 1e3",
          "acc = acc + 0x10", "acc = 05 - acc", "acc = -0 - acc", "acc = +5 - acc", "acc = acc + 5\r",
          "acc = acc + 5\r if acc < 3", std::string_view("acc = acc + 5\0", 14),
          std::string_view("acc = acc + 5 if acc > 3\0", 25)}) {
        CHECK_THROWS(std::invalid_argument, day11::parseInstruction(text));
    }
    // Out-of-range numbers in every position.
    for (const std::string_view text :
         {"acc = acc + 9223372036854775808", "acc = acc + -9223372036854775809", "acc = 9223372036854775808 - acc",
          "acc = -9223372036854775809 - acc", "acc = 99999999999999999999 - acc",
          "acc = acc + 1 if acc < 18446744073709551616", "acc = acc + 1 if acc > -18446744073709551615",
          "acc = acc + 1 if acc > 9223372036854775808"}) {
        CHECK_THROWS(std::out_of_range, day11::parseInstruction(text));
    }
    // Errors name the line.
    try {
        (void)day11::parseProgram("acc = acc + 1\r\nacc = acc + x\r\n");
        check(false, "error expected", __LINE__);
    } catch (const std::invalid_argument& error) {
        CHECK(std::string(error.what()) == "line 2: invalid number in \"acc = acc + x\"");
    }
    try {
        (void)day11::parseProgram("acc = acc + 1\nacc = acc + 2\nacc = 9223372036854775808 - acc");
        check(false, "error expected", __LINE__);
    } catch (const std::out_of_range& error) {
        CHECK(std::string(error.what()) == "line 3: 9223372036854775808 does not fit in a signed 64-bit integer");
    }
}

// Random programs against the reference interpreter. Values mix small numbers, large ones and the
// exact 64-bit extremes; thresholds often equal the current accumulator or its neighbours, so strict
// comparisons and boundary overflows are exercised.
void testGenerated() {
    std::mt19937_64 random(20261211);
    const auto pick = [&random](std::uint64_t n) { return random() % n; };
    const auto value = [&](Value near) -> Value {
        switch (pick(10)) {
        case 0:
        case 1:
        case 2:
            return static_cast<Value>(pick(201)) - 100;
        case 3:
            return static_cast<Value>(pick(2000001)) - 1000000;
        case 4:
            return static_cast<Value>(pick(2'000'000'000'000'001)) - 1'000'000'000'000'000;
        case 5:
            return static_cast<Value>(random()); // any 64-bit value
        case 6: {
            const Value extremes[] = {minV, minV + 1, minV + 2, maxV, maxV - 1, maxV - 2, -1, 0, 1};
            return extremes[pick(9)];
        }
        case 7:
            return (pick(2) == 0 ? maxV : minV) / static_cast<Value>(1 + pick(4));
        default: {
            const std::optional<Value> shifted = day11::checkedAdd(near, static_cast<Value>(pick(3)) - 1);
            return shifted ? *shifted : near;
        }
        }
    };

    int programs = 0;
    int completed = 0;
    int overflowed = 0;
    std::size_t instructions = 0;
    std::size_t executed = 0;
    std::size_t skippedOverflows = 0;
    std::size_t ties = 0;
    std::size_t extremeResults = 0;
    for (int trial = 0; trial < 4000; ++trial) {
        const std::size_t length = 1 + pick(trial < 2000 ? 8 : 60);
        Value initial = value(0);
        std::string text;
        std::vector<Instruction> written;
        Value acc = initial; // an estimate used to aim thresholds; the reference decides
        for (std::size_t i = 0; i < length; ++i) {
            Instruction instruction;
            instruction.operation = pick(2) == 0 ? Operation::add : Operation::subtractFrom;
            instruction.condition = static_cast<Condition>(pick(3));
            instruction.operand = pick(3) == 0 ? value(0) : static_cast<Value>(pick(2001)) - 1000;
            if (instruction.condition != Condition::always) {
                instruction.threshold = value(acc);
            }
            if (const std::optional<Value> next = day11::step(instruction, acc)) {
                acc = *next;
            }
            written.push_back(instruction);
            text += render(instruction);
            if (i + 1 < length || pick(2) == 0) {
                text += pick(2) == 0 ? "\r\n" : "\n";
            }
        }
        ++programs;
        instructions += length;
        const std::vector<Instruction> program = day11::parseProgram(text);
        CHECK(program == written);
        std::istringstream stream(text);
        CHECK(day11::parseProgram(stream) == written);

        const Reference reference = referenceRun(text, initial);
        skippedOverflows += reference.skippedOverflows;
        ties += reference.thresholdTies;
        executed += reference.executed;
        if (reference.overflow) {
            ++overflowed;
            CHECK(overflowAt(text, initial) == reference.failedInstruction);
            CHECK(day11::run(std::span<const Instruction>(program).first(reference.failedInstruction - 1), initial) ==
                  reference.acc);
        } else {
            ++completed;
            CHECK(day11::run(program, initial) == reference.acc);
            extremeResults += reference.acc == minV || reference.acc == maxV ? 1 : 0;
        }
    }
    std::cout << "generated: " << programs << " programs (" << instructions << " instructions, " << executed
              << " executed), " << completed << " completed, " << overflowed << " overflowed; " << ties
              << " threshold ties, " << skippedOverflows << " skipped overflowing operations, " << extremeResults
              << " results at INT64_MIN/MAX\n";
    // Coverage guards: the generator must keep exercising every interesting case.
    CHECK(completed >= 1000);
    CHECK(overflowed >= 300);
    CHECK(ties >= 500);
    CHECK(skippedOverflows >= 100);
    CHECK(extremeResults >= 5);
}

// ============================== Part 2 ==============================

using day11::Interval;
using IntervalList = std::vector<Interval>;

constexpr IntervalList exampleSolutions() {
    return {{412, 412}, {415, 416}, {421, 424}, {429, 430}, {433, 433}, {438, 438}, {441, 442},
            {447, 450}, {455, 456}, {459, 460}, {463, 464}, {469, 472}, {477, 478}, {481, 481},
            {486, 486}, {489, 490}, {495, 498}, {503, 504}, {507, 507}};
}

// Compile-time checks: the whole example solution set, the inverse maps, clipping and counting.
static_assert(day11::preimage(day11::parseProgram(example), 2026) == exampleSolutions());
static_assert(day11::part2(day11::parseProgram(example)) == 40);
static_assert(day11::executedPredecessors(Instruction{5, 0, Operation::add, Condition::always}, Interval{10, 20}) == Interval{5, 15});
static_assert(day11::executedPredecessors(Instruction{5, 0, Operation::subtractFrom, Condition::always}, Interval{10, 20}) ==
              Interval{-15, -5});
static_assert(day11::clipToDomain(Interval{0, 10}, Instruction{0, 5, Operation::add, Condition::less}, true) == Interval{0, 4});
static_assert(day11::clipToDomain(Interval{0, 10}, Instruction{0, 5, Operation::add, Condition::less}, false) == Interval{5, 10});
static_assert(day11::clipToDomain(Interval{0, 10}, Instruction{0, 5, Operation::add, Condition::greater}, true) == Interval{6, 10});
static_assert(day11::clipToDomain(Interval{0, 10}, Instruction{0, 5, Operation::add, Condition::greater}, false) == Interval{0, 5});
static_assert(day11::countValues(IntervalList{{minV, -1}, {1, maxV}}) == std::numeric_limits<std::uint64_t>::max());
static_assert(day11::magnitudeBound(day11::parseProgram(example), 2026) == 24847);

// The integers of a set as a normalized list, by grouping consecutive values (independent of the
// production normalization).
IntervalList runsOf(const std::set<Value>& values) {
    IntervalList runs;
    for (const Value v : values) {
        if (!runs.empty() && runs.back().last + 1 == v) {
            runs.back().last = v;
        } else {
            runs.push_back({v, v});
        }
    }
    return runs;
}

std::set<Value> valuesOf(const IntervalList& intervals) {
    std::set<Value> values;
    for (const Interval& interval : intervals) {
        // Only small, valid intervals are expanded (a broken list must fail, not loop or exhaust memory).
        if (interval.first > interval.last ||
            static_cast<std::uint64_t>(interval.last) - static_cast<std::uint64_t>(interval.first) > 1'000'000) {
            check(false, "valuesOf needs small non-empty intervals", __LINE__);
            continue;
        }
        for (Value v = interval.first;; ++v) {
            values.insert(v);
            if (v == interval.last) {
                break;
            }
        }
    }
    return values;
}

bool holdsRef(const Instruction& instruction, Value p) {
    return instruction.condition == Condition::always ||
           (instruction.condition == Condition::less ? p < instruction.threshold : p > instruction.threshold);
}

// Reference reverse step on explicit integers: each output v has the executed candidate p (op(p) = v,
// kept when the condition holds for p) and the skipped candidate v (kept when it fails for v).
std::set<Value> explicitStep(const Instruction& instruction, const std::set<Value>& outputs) {
    std::set<Value> predecessors;
    for (const Value v : outputs) {
        const Value p = instruction.operation == Operation::add ? v - instruction.operand : instruction.operand - v;
        if (holdsRef(instruction, p)) {
            predecessors.insert(p);
        }
        if (instruction.condition != Condition::always && !holdsRef(instruction, v)) {
            predecessors.insert(v);
        }
    }
    return predecessors;
}

// Reference reverse step on half-open intervals [lo, hi), united by an event sweep (starts before
// ends at equal coordinates, so touching pieces join). Requires values well inside int64.
using HalfOpen = std::pair<Value, Value>;

std::vector<HalfOpen> sweepUnion(const std::vector<HalfOpen>& pieces) {
    std::vector<std::pair<Value, int>> events; // (coordinate, 0 = start / 1 = end)
    for (const auto& [lo, hi] : pieces) {
        if (lo < hi) {
            events.emplace_back(lo, 0);
            events.emplace_back(hi, 1);
        }
    }
    std::sort(events.begin(), events.end());
    std::vector<HalfOpen> united;
    int depth = 0;
    Value start = 0;
    for (const auto& [x, kind] : events) {
        if (kind == 0) {
            if (depth++ == 0) {
                start = x;
            }
        } else if (--depth == 0) {
            united.emplace_back(start, x);
        }
    }
    return united;
}

std::vector<HalfOpen> halfOpenStep(const Instruction& in, const std::vector<HalfOpen>& outputs) {
    std::vector<HalfOpen> pieces;
    const Value x = in.operand;
    const Value y = in.threshold;
    for (const auto& [lo, hi] : outputs) {
        HalfOpen p = in.operation == Operation::add ? HalfOpen{lo - x, hi - x} : HalfOpen{x - hi + 1, x - lo + 1};
        if (in.condition == Condition::less) {
            p.second = std::min(p.second, y);
            pieces.push_back(p);
            pieces.emplace_back(std::max(lo, y), hi);
        } else if (in.condition == Condition::greater) {
            p.first = std::max(p.first, y + 1);
            pieces.push_back(p);
            pieces.emplace_back(lo, std::min(hi, y + 1));
        } else {
            pieces.push_back(p);
        }
    }
    return sweepUnion(pieces);
}

IntervalList inclusive(const std::vector<HalfOpen>& halfOpen) {
    IntervalList intervals;
    for (const auto& [lo, hi] : halfOpen) {
        intervals.push_back({lo, hi - 1});
    }
    return intervals;
}

IntervalList reverseOne(std::string_view line, const IntervalList& outputs) {
    return day11::reverseStep(day11::parseInstruction(line), outputs);
}

IntervalList preimageOf(std::string_view text, Value target) {
    return day11::preimage(day11::parseProgram(text), target);
}

void testPart2Example() {
    const std::vector<Instruction> program = day11::parseProgram(example);
    const IntervalList solutions = day11::preimage(program, 2026);
    CHECK(solutions == exampleSolutions());
    CHECK(day11::part2(program) == 40);
    const std::set<Value> expected{412, 415, 416, 421, 422, 423, 424, 429, 430, 433, 438, 441, 442, 447,
                                   448, 449, 450, 455, 456, 459, 460, 463, 464, 469, 470, 471, 472, 477,
                                   478, 481, 486, 489, 490, 495, 496, 497, 498, 503, 504, 507};
    CHECK(valuesOf(solutions) == expected);
    // Brute force over the proven bound |x| <= |T| + sum |X_i| = 24847 with the Part 1 interpreter.
    const Value bound = *day11::magnitudeBound(program, 2026);
    CHECK(bound == 24847);
    std::set<Value> forward;
    for (Value x = -bound; x <= bound; ++x) {
        if (day11::run(program, x) == 2026) {
            forward.insert(x);
        }
    }
    CHECK(forward == expected);
    // Reverse execution on individual values gives the same set.
    std::set<Value> values{2026};
    for (std::size_t i = program.size(); i-- > 0;) {
        values = explicitStep(program[i], values);
    }
    CHECK(values == expected);
    // The arbitrary-target solver: the example's own Part 1 result 3545 has 2026 among its sources.
    CHECK(valuesOf(day11::preimage(program, 3545)).contains(2026));
    for (const Value v : valuesOf(day11::preimage(program, 3545))) {
        CHECK(day11::run(program, v) == 3545);
    }
}

void testInverseAndClipping() {
    const auto make = [](Operation op, Value x, Condition c = Condition::always, Value y = 0) {
        return Instruction{x, y, op, c};
    };
    // Unconditional inverses, negative operands, identity.
    CHECK(day11::executedPredecessors(make(Operation::add, 5), {10, 20}) == (Interval{5, 15}));
    CHECK(day11::executedPredecessors(make(Operation::add, -5), {10, 20}) == (Interval{15, 25}));
    CHECK(day11::executedPredecessors(make(Operation::add, 0), {-3, 4}) == (Interval{-3, 4}));
    CHECK(day11::executedPredecessors(make(Operation::subtractFrom, 5), {10, 20}) == (Interval{-15, -5}));
    CHECK(day11::executedPredecessors(make(Operation::subtractFrom, -5), {-20, -10}) == (Interval{5, 15}));
    CHECK(day11::executedPredecessors(make(Operation::subtractFrom, 0), {7, 7}) == (Interval{-7, -7}));
    CHECK(day11::executedPredecessors(make(Operation::subtractFrom, -1), {0, maxV}) == (Interval{minV, -1}));
    CHECK(day11::executedPredecessors(make(Operation::add, 1), {minV + 1, maxV}) == (Interval{minV, maxV - 1}));

    // Endpoints beyond the int64 range are marked, with the side taken from the subtrahend's sign.
    using day11::Endpoint;
    using day11::Side;
    CHECK(day11::subtractEndpoint(minV, 1) == (Endpoint{minV, Side::below}));
    CHECK(day11::subtractEndpoint(maxV, -1) == (Endpoint{maxV, Side::above}));
    CHECK(day11::subtractEndpoint(0, minV) == (Endpoint{maxV, Side::above}));
    CHECK(day11::subtractEndpoint(-2, maxV) == (Endpoint{minV, Side::below}));
    CHECK(day11::subtractEndpoint(-1, maxV) == (Endpoint{minV, Side::inside}));
    CHECK(day11::subtractEndpoint(-1, minV) == (Endpoint{maxV, Side::inside}));
    CHECK(day11::subtractEndpoint(minV, 0) == (Endpoint{minV, Side::inside}));
    // Reflection reverses the endpoints and their sides: X - [v1, v2] = [X - v2, X - v1].
    const day11::InverseImage reflected = day11::inverseImage(make(Operation::subtractFrom, 0), {minV, 5});
    CHECK(reflected.first == (Endpoint{-5, Side::inside}) && reflected.last == (Endpoint{maxV, Side::above}));
    // Out-of-range predecessors: genuine when the true domain extends beyond that end of the range.
    CHECK_THROWS(std::overflow_error, day11::executedPredecessors(make(Operation::add, 1), {minV, minV}));
    CHECK_THROWS(std::overflow_error, day11::executedPredecessors(make(Operation::add, 1, Condition::less, 0), {minV, minV}));
    CHECK(!day11::executedPredecessors(make(Operation::add, 1, Condition::greater, 0), {minV, minV}));
    CHECK_THROWS(std::overflow_error, day11::executedPredecessors(make(Operation::add, -1, Condition::greater, 0), {maxV, maxV}));
    CHECK(!day11::executedPredecessors(make(Operation::add, -1, Condition::less, 0), {maxV, maxV}));
    // Partly beyond the range: the clamped end is clipped away, the in-range part is kept.
    CHECK(day11::executedPredecessors(make(Operation::add, 5, Condition::greater, minV + 2), {minV, minV + 10}) ==
          (Interval{minV + 3, minV + 5}));
    CHECK(day11::executedPredecessors(make(Operation::add, -5, Condition::less, maxV - 2), {maxV - 10, maxV}) ==
          (Interval{maxV - 5, maxV - 3}));
    CHECK(day11::executedPredecessors(make(Operation::subtractFrom, -1, Condition::greater, 0), {minV, 3}) ==
          (Interval{1, maxV}));
    CHECK(!day11::executedPredecessors(make(Operation::subtractFrom, -1, Condition::less, 0), {minV, minV})); // p = max
    CHECK_THROWS(std::overflow_error,
                 day11::executedPredecessors(make(Operation::subtractFrom, 0, Condition::greater, 0), {minV, minV})); // 2^63
    CHECK(!day11::executedPredecessors(make(Operation::subtractFrom, 0, Condition::less, 0), {minV, minV}));
    CHECK_THROWS(std::overflow_error,
                 day11::executedPredecessors(make(Operation::subtractFrom, -2, Condition::less, 0), {maxV, maxV}));

    // Clipping: both sides of each threshold, inclusive boundaries, negative values.
    const Instruction less5 = make(Operation::add, 0, Condition::less, 5);
    const Instruction greater5 = make(Operation::add, 0, Condition::greater, 5);
    const Instruction lessNeg = make(Operation::add, 0, Condition::less, -3);
    CHECK(!day11::clipToDomain({5, 10}, less5, true));
    CHECK(day11::clipToDomain({4, 10}, less5, true) == (Interval{4, 4}));
    CHECK(!day11::clipToDomain({0, 4}, less5, false));
    CHECK(day11::clipToDomain({0, 5}, less5, false) == (Interval{5, 5}));
    CHECK(!day11::clipToDomain({0, 5}, greater5, true));
    CHECK(day11::clipToDomain({0, 6}, greater5, true) == (Interval{6, 6}));
    CHECK(!day11::clipToDomain({6, 10}, greater5, false));
    CHECK(day11::clipToDomain({5, 10}, greater5, false) == (Interval{5, 5}));
    CHECK(day11::clipToDomain({-10, -1}, lessNeg, true) == (Interval{-10, -4}));
    CHECK(day11::clipToDomain({-10, -1}, lessNeg, false) == (Interval{-3, -1}));
    CHECK(day11::clipToDomain({1, 2}, make(Operation::add, 0), true) == (Interval{1, 2}));
    CHECK(!day11::clipToDomain({1, 2}, make(Operation::add, 0), false));
    // Extreme thresholds: empty true or false domains, Y - 1 and Y + 1 never overflow.
    const Interval all{minV, maxV};
    const Instruction lessMin = make(Operation::add, 0, Condition::less, minV);
    const Instruction greaterMax = make(Operation::add, 0, Condition::greater, maxV);
    const Instruction lessMax = make(Operation::add, 0, Condition::less, maxV);
    const Instruction greaterMin = make(Operation::add, 0, Condition::greater, minV);
    CHECK(!day11::clipToDomain(all, lessMin, true));
    CHECK(day11::clipToDomain(all, lessMin, false) == all);
    CHECK(!day11::clipToDomain(all, greaterMax, true));
    CHECK(day11::clipToDomain(all, greaterMax, false) == all);
    CHECK(day11::clipToDomain(all, lessMax, true) == (Interval{minV, maxV - 1}));
    CHECK(day11::clipToDomain(all, lessMax, false) == (Interval{maxV, maxV}));
    CHECK(day11::clipToDomain(all, greaterMin, true) == (Interval{minV + 1, maxV}));
    CHECK(day11::clipToDomain(all, greaterMin, false) == (Interval{minV, minV}));
    CHECK(!day11::clipToDomain({maxV, maxV}, lessMax, true));
    CHECK(!day11::clipToDomain({minV, minV}, greaterMin, true));
}

void testPredecessorCounts() {
    // Zero, one and two predecessors of a single output value.
    CHECK(reverseOne("acc = acc + 5 if acc < 0", {{3, 3}}) == (IntervalList{{-2, -2}, {3, 3}}));
    CHECK(reverseOne("acc = acc + 5 if acc < 0", {{7, 7}}) == (IntervalList{{7, 7}}));
    CHECK(reverseOne("acc = acc + 5 if acc > 0", {{3, 3}}).empty());
    // Threshold boundaries: the executed branch is tested on the predecessor.
    CHECK(reverseOne("acc = acc + 1 if acc < 5", {{5, 5}}) == (IntervalList{{4, 5}})); // 4 executes, 5 skips
    CHECK(reverseOne("acc = acc + 1 if acc < 5", {{6, 6}}) == (IntervalList{{6, 6}})); // 5 does not execute
    CHECK(reverseOne("acc = acc + 1 if acc < 5", {{4, 4}}) == (IntervalList{{3, 3}})); // 4 would execute
    CHECK(reverseOne("acc = 10 - acc if acc > 3", {{7, 7}}).empty());                  // 3 does not execute
    CHECK(reverseOne("acc = 10 - acc if acc > 3", {{6, 6}}) == (IntervalList{{4, 4}}));
    CHECK(reverseOne("acc = 10 - acc if acc > 3", {{2, 2}}) == (IntervalList{{2, 2}, {8, 8}}));
    // Reflection reverses interval order; the result is still ascending.
    CHECK(reverseOne("acc = 100 - acc", {{1, 2}, {5, 7}, {10, 10}}) == (IntervalList{{90, 90}, {93, 95}, {98, 99}}));
    CHECK(reverseOne("acc = -100 - acc", {{-7, -5}, {0, 0}}) == (IntervalList{{-100, -100}, {-95, -93}}));
    // Branches merging into one interval (executed [-10, 4] and skipped [5, 20] touch).
    CHECK(reverseOne("acc = 10 - acc if acc < 5", {{0, 20}}) == (IntervalList{{-10, 20}}));
    // Several output intervals collapsing into one predecessor interval.
    // executed p = v - 2 > 0: [1, 2] and [3, 3]; skipped p <= 0: [0, 0]
    CHECK(reverseOne("acc = acc + 2 if acc > 0", {{0, 0}, {3, 4}, {5, 5}}) == (IntervalList{{0, 3}}));
    CHECK(reverseOne("acc = acc + 2 if acc > 0", {{0, 0}, {2, 3}, {5, 5}}) == (IntervalList{{0, 1}, {3, 3}}));
    // Identity operations.
    const IntervalList set{{-9, -4}, {0, 0}, {6, 11}};
    CHECK(reverseOne("acc = acc + 0", set) == set);
    CHECK(reverseOne("acc = acc + 0 if acc < 3", set) == set);
    CHECK(preimageOf("acc = 0 - acc\nacc = 0 - acc\n", 17) == (IntervalList{{17, 17}}));
    CHECK(reverseOne("acc = acc + 4", {}).empty());

    // Every operation x condition x operand x threshold on several output sets, against the explicit
    // reverse step and against forward execution over a window that contains every predecessor.
    const std::vector<IntervalList> outputSets{{}, {{0, 0}}, {{-1, 1}}, {{-5, -3}, {2, 2}, {4, 9}}, {{-10, 10}}, {{-12, -12}, {12, 12}}};
    int combinations = 0;
    for (const Operation op : {Operation::add, Operation::subtractFrom}) {
        for (const Condition c : {Condition::always, Condition::less, Condition::greater}) {
            for (const Value x : {Value{-3}, Value{0}, Value{4}}) {
                for (const Value y : {Value{-2}, Value{0}, Value{3}}) {
                    const Instruction instruction{x, c == Condition::always ? 0 : y, op, c};
                    for (const IntervalList& outputs : outputSets) {
                        const IntervalList got = day11::reverseStep(instruction, outputs);
                        CHECK(day11::isNormalized(got));
                        const std::set<Value> outs = valuesOf(outputs);
                        CHECK(runsOf(explicitStep(instruction, outs)) == got);
                        std::set<Value> forward;
                        for (Value p = -20; p <= 20; ++p) {
                            if (outs.contains(*day11::step(instruction, p))) {
                                forward.insert(p);
                            }
                        }
                        CHECK(runsOf(forward) == got);
                        ++combinations;
                    }
                }
            }
        }
    }
    CHECK(combinations == 2 * 3 * 3 * 3 * 6);
}

void testIntervalLists() {
    const auto normalized = [](IntervalList list) {
        day11::normalize(list);
        return list;
    };
    CHECK(normalized({}).empty());
    CHECK(normalized({{3, 3}}) == (IntervalList{{3, 3}}));
    CHECK(normalized({{5, 6}, {1, 2}}) == (IntervalList{{1, 2}, {5, 6}}));               // disjoint, unsorted
    CHECK(normalized({{1, 3}, {4, 6}}) == (IntervalList{{1, 6}}));                       // adjacent
    CHECK(normalized({{1, 5}, {3, 8}}) == (IntervalList{{1, 8}}));                       // overlapping
    CHECK(normalized({{1, 9}, {3, 4}, {2, 2}}) == (IntervalList{{1, 9}}));               // nested
    CHECK(normalized({{2, 2}, {2, 2}, {-2, -2}}) == (IntervalList{{-2, -2}, {2, 2}}));   // duplicates
    CHECK(normalized({{0, 1}, {4, 5}, {2, 3}, {6, 7}}) == (IntervalList{{0, 7}}));       // many into one
    CHECK(normalized({{maxV, maxV}, {maxV - 1, maxV - 1}}) == (IntervalList{{maxV - 1, maxV}}));
    CHECK(normalized({{minV + 1, 5}, {minV, minV}}) == (IntervalList{{minV, 5}}));
    CHECK(normalized({{0, maxV}, {minV, -1}}) == (IntervalList{{minV, maxV}}));
    CHECK(normalized({{minV, maxV}, {0, 0}}) == (IntervalList{{minV, maxV}}));

    IntervalList merged;
    day11::mergeNormalized(IntervalList{{0, 1}, {4, 5}}, IntervalList{{2, 3}, {6, 7}}, merged);
    CHECK(merged == (IntervalList{{0, 7}}));
    day11::mergeNormalized(IntervalList{{0, 1}, {10, 11}}, IntervalList{{4, 5}}, merged);
    CHECK(merged == (IntervalList{{0, 1}, {4, 5}, {10, 11}}));
    day11::mergeNormalized(IntervalList{{-5, 5}}, IntervalList{{-2, 0}, {3, 9}}, merged);
    CHECK(merged == (IntervalList{{-5, 9}}));
    day11::mergeNormalized(IntervalList{}, IntervalList{{1, 1}}, merged);
    CHECK(merged == (IntervalList{{1, 1}}));
    day11::mergeNormalized(IntervalList{{maxV - 1, maxV}}, IntervalList{{maxV, maxV}}, merged);
    CHECK(merged == (IntervalList{{maxV - 1, maxV}}));
    IntervalList list{{0, maxV}};
    day11::appendCoalesced(list, {maxV, maxV});
    CHECK(list == (IntervalList{{0, maxV}}));

    CHECK(day11::isNormalized(IntervalList{}));
    CHECK(day11::isNormalized(IntervalList{{minV, minV}, {minV + 2, maxV}}));
    CHECK(!day11::isNormalized(IntervalList{{minV, minV}, {minV + 1, maxV}})); // adjacent
    CHECK(!day11::isNormalized(IntervalList{{3, 4}, {1, 1}}));                 // unsorted
    CHECK(!day11::isNormalized(IntervalList{{1, 4}, {4, 6}}));                 // overlapping
    CHECK(!day11::isNormalized(IntervalList{{2, 1}}));                         // empty interval

    // Counting: inclusive cardinalities, beyond INT64_MAX, and the 2^64 limit.
    CHECK(day11::countValues(IntervalList{}) == 0);
    CHECK(day11::countValues(IntervalList{{5, 5}}) == 1);
    CHECK(day11::countValues(IntervalList{{-3, 3}, {10, 19}}) == 17);
    CHECK(day11::countValues(IntervalList{{minV, 0}}) == (std::uint64_t{1} << 63) + 1);
    CHECK(day11::countValues(IntervalList{{minV, maxV - 1}}) == std::numeric_limits<std::uint64_t>::max());
    CHECK(day11::countValues(IntervalList{{minV + 1, maxV}}) == std::numeric_limits<std::uint64_t>::max());
    CHECK(day11::countValues(IntervalList{{minV, -2}, {0, maxV}}) == std::numeric_limits<std::uint64_t>::max());
    CHECK_THROWS(std::overflow_error, day11::countValues(IntervalList{{minV, maxV}}));
    CHECK_THROWS(std::invalid_argument, day11::countValues(IntervalList{{1, 4}, {5, 6}}));
}

// Programs: empty results, huge contiguous preimages, and arithmetic at the int64 limits.
void testPart2Programs() {
    // No valid preimage, at the last instruction or after an earlier reversal.
    CHECK(preimageOf("acc = acc + 5 if acc > 0", 3).empty());
    CHECK(day11::part2(day11::parseProgram("acc = acc + 1\nacc = 2025 - acc if acc > 0\nacc = acc + 5 if acc > 3000")) == 0);
    CHECK(preimageOf("acc = acc + 1 if acc > 9\nacc = acc + 5 if acc > 0", 3).empty());
    // A program reaching only a single value.
    CHECK(preimageOf("acc = acc + 1", 2026) == (IntervalList{{2025, 2025}}));

    // Binary decomposition: subtracting 2^i when acc >= 2^i, for i = 62..0, maps [0, 2^63 - 1] to 0
    // and nothing else to 0, so the preimage is one contiguous interval of 2^63 values.
    const auto binaryDecomposition = [](int topBit) {
        std::string text;
        for (int i = topBit; i >= 0; --i) {
            const Value power = Value{1} << i;
            text += "acc = acc + " + std::to_string(-power) + " if acc > " + std::to_string(power - 1) + "\n";
        }
        return text;
    };
    // A 12-bit version first: if merging were broken, the 63-bit version would need ~2^63 intervals.
    const IntervalList small = preimageOf(binaryDecomposition(11), 0);
    CHECK(small == (IntervalList{{0, 4095}}));
    CHECK(runsOf(valuesOf(small)) == small);
    if (small != IntervalList{{0, 4095}}) {
        return;
    }
    const std::string bits = binaryDecomposition(62);
    CHECK(preimageOf(bits, 0) == (IntervalList{{0, maxV}}));
    CHECK(day11::countValues(preimageOf(bits, 0)) == std::uint64_t{1} << 63);
    CHECK(day11::magnitudeBound(day11::parseProgram(bits), 0) == maxV); // sum of 2^i = 2^63 - 1
    for (const Value x : {Value{0}, Value{1}, Value{123456789}, maxV - 1, maxV}) {
        CHECK(runText(bits, x) == 0);
    }
    CHECK(runText(bits, -1) == -1);
    // Folding negatives first (x -> -1 - x for x < 0) makes every int64 a solution: 2^64 values.
    const std::string fold = "acc = -1 - acc if acc < 0\n" + bits;
    CHECK(preimageOf(fold, 0) == (IntervalList{{minV, maxV}}));
    CHECK(!day11::magnitudeBound(day11::parseProgram(fold), 0)); // the bound is sufficient, not necessary
    CHECK_THROWS(std::overflow_error, day11::countValues(preimageOf(fold, 0)));
    CHECK(runText(fold, minV) == 0);
    // Dropping the top bit halves the interval: 2^62 values, and 2^62 + 2^62 with the fold.
    const std::string lowBits = bits.substr(bits.find('\n') + 1);
    CHECK(day11::countValues(preimageOf(lowBits, 0)) == std::uint64_t{1} << 62);
    CHECK(preimageOf("acc = -1 - acc if acc < 0\n" + lowBits, 0) == (IntervalList{{-(Value{1} << 62), (Value{1} << 62) - 1}}));

    // Predecessors outside int64 are rejected, never dropped.
    const std::string maxText = std::to_string(maxV);
    const std::string minText = std::to_string(minV);
    CHECK_THROWS(std::overflow_error, preimageOf("acc = acc + 1", minV));    // needs min - 1
    CHECK_THROWS(std::overflow_error, preimageOf("acc = acc + -1", maxV));   // needs max + 1
    CHECK_THROWS(std::overflow_error, preimageOf("acc = 0 - acc", minV));    // needs 2^63
    CHECK_THROWS(std::overflow_error, preimageOf("acc = -2 - acc", maxV));   // needs min - 1
    // Genuine integer solutions beyond the range even though no int64 value executes the condition:
    // min - 1 < min, and max + 1 > max.
    CHECK_THROWS(std::overflow_error, preimageOf("acc = acc + 1 if acc < " + minText, minV));
    CHECK_THROWS(std::overflow_error, preimageOf("acc = acc + -1 if acc > " + maxText, maxV));
    CHECK_THROWS(std::overflow_error, preimageOf("acc = 0 - acc if acc > 0", minV)); // 2^63 > 0
    // Out-of-range candidates outside the true domain are not predecessors and need no rejection.
    CHECK(preimageOf("acc = acc + 1 if acc > 0", minV) == (IntervalList{{minV, minV}}));    // min - 1 is not > 0
    CHECK(preimageOf("acc = acc + -1 if acc < 0", maxV) == (IntervalList{{maxV, maxV}}));   // max + 1 is not < 0
    CHECK(preimageOf("acc = 0 - acc if acc < 0", minV).empty());                            // 2^63 is not < 0
    CHECK(preimageOf("acc = -2 - acc if acc > 0", maxV).empty());                           // min - 1 is not > 0
    CHECK(runText("acc = acc + 1 if acc > 0", minV) == minV);
    CHECK(runText("acc = acc + -1 if acc < 0", maxV) == maxV);
    // Conservative rejection (documented): the first instruction makes acc >= 0, so the second ends
    // at >= 1 and the true preimage of INT64_MIN is empty, but reversing the second instruction
    // already needs min - 1, so the solver rejects instead of tracking it.
    try {
        (void)preimageOf("acc = 0 - acc if acc < 0\nacc = acc + 1", minV);
        check(false, "conservative overflow expected", __LINE__);
    } catch (const std::overflow_error& error) {
        CHECK(std::string(error.what()).starts_with("instruction 2:"));
    }
    // A solution whose forward path leaves int64 and comes back: max - 5 -> max + 5 -> max - 5.
    CHECK_THROWS(std::overflow_error, preimageOf("acc = acc + 10\nacc = acc + -10", maxV - 5));
    try {
        (void)preimageOf("acc = acc + 1\nacc = acc + 10\nacc = acc + -10\nacc = acc + 0", maxV - 5);
        check(false, "overflow expected", __LINE__);
    } catch (const std::overflow_error& error) {
        CHECK(std::string(error.what()) ==
              "instruction 3: a predecessor accumulator lies outside the supported signed 64-bit range");
    }
    // Exact boundaries that do fit.
    CHECK(preimageOf("acc = -1 - acc", minV) == (IntervalList{{maxV, maxV}}));
    CHECK(preimageOf("acc = acc + " + maxText, maxV) == (IntervalList{{0, 0}}));
    CHECK(preimageOf("acc = acc + " + minText, -1) == (IntervalList{{maxV, maxV}}));
    CHECK(preimageOf("acc = " + minText + " - acc", minV) == (IntervalList{{0, 0}}));
    CHECK(preimageOf("acc = acc + 1 if acc < " + minText, minV + 1) == (IntervalList{{minV + 1, minV + 1}}));
    CHECK(preimageOf("acc = acc + -1 if acc > " + maxText, maxV - 1) == (IntervalList{{maxV - 1, maxV - 1}}));
    CHECK(preimageOf("acc = acc + 0 if acc < " + maxText, maxV) == (IntervalList{{maxV, maxV}}));
    // A wide interval partly translated beyond the range, with the condition excluding that part.
    CHECK(day11::reverseStep(day11::parseInstruction("acc = acc + 5 if acc > 0"), IntervalList{{minV, minV + 1}}) ==
          (IntervalList{{minV, minV + 1}}));
    // The example's bound and the bound's own limits.
    CHECK(day11::magnitudeBound(day11::parseProgram(example), 2026) == 24847);
    CHECK(!day11::magnitudeBound(day11::parseProgram("acc = acc + 0"), minV));
    CHECK(day11::magnitudeBound(day11::parseProgram("acc = acc + 0"), minV + 1) == maxV);
    CHECK(day11::magnitudeBound(day11::parseProgram("acc = acc + " + minText), 0) == std::nullopt);
    CHECK(day11::magnitudeBound(day11::parseProgram("acc = acc + 1\nacc = -1 - acc"), maxV - 2) == maxV);
    CHECK(!day11::magnitudeBound(day11::parseProgram("acc = acc + 1\nacc = -1 - acc"), maxV - 1));
}

// Small random programs: the production preimage after every reverse step equals the explicit
// integer reverse solver, and the final set equals forward brute force over the proven bound.
void testPart2GeneratedSmall() {
    std::mt19937_64 random(11022026);
    const auto pick = [&random](Value lo, Value hi) {
        return lo + static_cast<Value>(random() % static_cast<std::uint64_t>(hi - lo + 1));
    };
    int trials = 0;
    int nonEmpty = 0;
    int multiInterval = 0;
    int boundaryTies = 0;
    std::size_t maxIntervals = 0;
    std::size_t solutions = 0;
    for (int trial = 0; trial < 3000; ++trial) {
        std::vector<Instruction> program(static_cast<std::size_t>(pick(1, 9)));
        for (Instruction& instruction : program) {
            instruction.operation = pick(0, 1) == 0 ? Operation::add : Operation::subtractFrom;
            instruction.condition = static_cast<Condition>(pick(0, 2));
            instruction.operand = pick(-6, 6);
            instruction.threshold = instruction.condition == Condition::always ? 0 : pick(-8, 8);
        }
        const Value target = trial % 2 == 0 ? pick(-10, 10) : day11::run(program, pick(-15, 15)); // half reachable
        ++trials;

        IntervalList current{{target, target}};
        std::set<Value> explicitValues{target};
        day11::ReverseBuffers buffers;
        IntervalList next;
        for (std::size_t i = program.size(); i-- > 0;) {
            day11::reverseStep(program[i], current, next, buffers, i + 1);
            current.swap(next);
            explicitValues = explicitStep(program[i], explicitValues);
            CHECK(day11::isNormalized(current));
            CHECK(current == runsOf(explicitValues));
        }
        const IntervalList result = day11::preimage(program, target);
        CHECK(result == current);

        const Value bound = *day11::magnitudeBound(program, target);
        std::set<Value> forward;
        for (Value x = -bound - 3; x <= bound + 3; ++x) { // a margin beyond the bound must stay empty
            if (day11::run(program, x) == target) {
                forward.insert(x);
            }
        }
        CHECK(runsOf(forward) == result);
        CHECK(day11::countValues(result) == forward.size());
        for (const Instruction& instruction : program) {
            boundaryTies += instruction.condition != Condition::always && forward.contains(instruction.threshold) ? 1 : 0;
        }
        nonEmpty += result.empty() ? 0 : 1;
        multiInterval += result.size() >= 2 ? 1 : 0;
        maxIntervals = std::max(maxIntervals, result.size());
        solutions += forward.size();
    }
    std::cout << "part 2 small: " << trials << " programs, " << nonEmpty << " with solutions, " << multiInterval
              << " with several intervals (max " << maxIntervals << "), " << solutions << " solutions in total\n";
    CHECK(nonEmpty >= 1200);
    CHECK(multiInterval >= 300);
    CHECK(maxIntervals >= 6);
    CHECK(boundaryTies >= 100);
}

// Longer programs with large values: every reverse step against the half-open sweep reference, and
// every final endpoint (and its outside neighbours) through the forward interpreter.
void testPart2GeneratedLarge() {
    std::mt19937_64 random(20261111);
    const auto pick = [&random](Value lo, Value hi) {
        return lo + static_cast<Value>(random() % static_cast<std::uint64_t>(hi - lo + 1));
    };
    std::size_t maxIntervals = 0;
    std::size_t peakStep = 0;
    int checkedEndpoints = 0;
    for (int trial = 0; trial < 300; ++trial) {
        const Value scale = trial % 3 == 0 ? 1'000 : 1'000'000'000;
        std::vector<Instruction> program(static_cast<std::size_t>(pick(20, 150)));
        // Thresholds follow the forward paths of a few random starting values so that the
        // conditions keep splitting the sets.
        std::vector<Value> paths{pick(-scale, scale), pick(-scale, scale), pick(-scale, scale), pick(-scale, scale)};
        for (Instruction& instruction : program) {
            instruction.operation = pick(0, 1) == 0 ? Operation::add : Operation::subtractFrom;
            instruction.condition = static_cast<Condition>(pick(0, 4) % 3);
            instruction.operand = pick(-scale, scale);
            if (instruction.condition != Condition::always) {
                instruction.threshold = paths[static_cast<std::size_t>(pick(0, 3))] + pick(-scale / 10, scale / 10);
            }
            for (Value& v : paths) {
                v = *day11::step(instruction, v);
            }
        }
        const Value target = paths[0];

        IntervalList current{{target, target}};
        std::vector<HalfOpen> reference{{target, target + 1}};
        day11::ReverseBuffers buffers;
        IntervalList next;
        for (std::size_t i = program.size(); i-- > 0;) {
            day11::reverseStep(program[i], current, next, buffers, i + 1);
            current.swap(next);
            reference = halfOpenStep(program[i], reference);
            CHECK(day11::isNormalized(current));
            CHECK(current == inclusive(reference));
            peakStep = std::max(peakStep, current.size());
        }
        const IntervalList result = day11::preimage(program, target);
        CHECK(result == current);
        CHECK(!result.empty()); // the target was reached from paths[0]'s start
        maxIntervals = std::max(maxIntervals, result.size());
        for (std::size_t k = 0; k < result.size(); ++k) {
            CHECK(day11::run(program, result[k].first) == target);
            CHECK(day11::run(program, result[k].last) == target);
            CHECK(day11::run(program, result[k].first - 1) != target);
            CHECK(day11::run(program, result[k].last + 1) != target);
            const Value inside = result[k].first + static_cast<Value>(random() % static_cast<std::uint64_t>(result[k].last - result[k].first + 1));
            CHECK(day11::run(program, inside) == target);
            checkedEndpoints += 2;
        }
    }
    std::cout << "part 2 large: 300 programs, every step equal to the half-open sweep reference; peak " << peakStep
              << " intervals, max final " << maxIntervals << "; " << checkedEndpoints << " endpoints replayed\n";
    CHECK(peakStep >= 100);
    CHECK(maxIntervals >= 50);
}

// An unexpected exception counts as a failure instead of ending the run.
void runTest(const char* name, void (*test)()) {
    try {
        test();
    } catch (const std::exception& error) {
        ++failures;
        std::cerr << "FAILED: " << name << " threw: " << error.what() << '\n';
    }
}

} // namespace

int main() {
    runTest("testExample", testExample);
    runTest("testOperationsAndConditions", testOperationsAndConditions);
    runTest("testSequences", testSequences);
    runTest("testOverflow", testOverflow);
    runTest("testNumbers", testNumbers);
    runTest("testParsing", testParsing);
    runTest("testGenerated", testGenerated);
    runTest("testPart2Example", testPart2Example);
    runTest("testInverseAndClipping", testInverseAndClipping);
    runTest("testPredecessorCounts", testPredecessorCounts);
    runTest("testIntervalLists", testIntervalLists);
    runTest("testPart2Programs", testPart2Programs);
    runTest("testPart2GeneratedSmall", testPart2GeneratedSmall);
    runTest("testPart2GeneratedLarge", testPart2GeneratedLarge);
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day11 tests passed\n";
    return EXIT_SUCCESS;
}
