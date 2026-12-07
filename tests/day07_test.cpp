#include "day07.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <regex>
#include <set>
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

using day07::Dyadic;
using day07::Point;

constexpr std::int64_t int64Max = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t int64Min = std::numeric_limits<std::int64_t>::min();

// ---- Exact dyadic arithmetic, verified at compile time ----

static_assert(Dyadic::fromParts(4, 2) == Dyadic(1)); // normalized: 4/4 = 1
static_assert(Dyadic::fromParts(0, 5) == Dyadic(0));
static_assert(Dyadic::fromParts(-6, 2) == Dyadic::fromParts(-3, 1));
static_assert(midpoint(Dyadic(1), Dyadic(2)) == Dyadic::fromParts(3, 1));
static_assert(midpoint(Dyadic(-1), Dyadic(2)) == Dyadic::fromParts(1, 1));
static_assert(midpoint(Dyadic(-3), Dyadic(3)) == Dyadic(0));
static_assert(midpoint(Dyadic::fromParts(1, 1), Dyadic::fromParts(3, 1)) == Dyadic(1)); // 1/2, 3/2 -> 1
static_assert(Dyadic(5) + Dyadic::fromParts(-1, 1) == Dyadic::fromParts(9, 1));
static_assert(Dyadic::fromParts(1, 2) + Dyadic::fromParts(3, 2) == Dyadic(1));
static_assert(midpoint(Dyadic(int64Max), Dyadic(0)) == Dyadic::fromParts(int64Max, 1));
static_assert(Dyadic(int64Max) + Dyadic(int64Min) == Dyadic(-1));

void testDyadicLimits() {
    CHECK_THROWS(std::overflow_error, Dyadic(int64Max) + Dyadic(1));
    CHECK_THROWS(std::overflow_error, Dyadic(int64Min) + Dyadic(-1));
    CHECK_THROWS(std::overflow_error, midpoint(Dyadic(int64Max), Dyadic(1))); // the sum does not fit
    CHECK_THROWS(std::overflow_error, Dyadic::fromParts(1, 63));
    CHECK(Dyadic::fromParts(1, 62).exponent() == 62);
    CHECK_THROWS(std::overflow_error, midpoint(Dyadic::fromParts(1, 62), Dyadic(0)));         // 2^-63
    CHECK_THROWS(std::overflow_error, Dyadic::fromParts(1, 62) + Dyadic(2));                   // 2 * 2^62 overflows
    std::ostringstream text;
    text << Point{Dyadic::fromParts(-3, 2), Dyadic(7)} << ' ' << Point{Dyadic(0), Dyadic::fromParts(int64Max, 1)};
    CHECK(text.str() == "-3/4,7 0,9223372036854775807/2");
}

// ---- Helpers ----

day07::Document parseText(const std::string& text) {
    std::istringstream stream(text);
    return day07::parseDocument(stream);
}

std::string locateIn(const std::string& text, const std::string& target = "SHOVEL") {
    std::ostringstream out;
    out << day07::locate(parseText(text), target);
    return out.str();
}

const std::string exampleText = "A is at 10606,13707\nB is +17,-161 from A\nC is -91,+60 from D\nE is at 10379,13888\n"
                                "G is +0,-0 from H\nSHOVEL is between F and C\nF is at 9960,13817\nD is between E and B\n";

// ---- Independent reference: regex parser, reduced fractions, repeated full passes ----

struct Fraction {
    std::int64_t num = 0;
    std::int64_t den = 1;

    static Fraction of(std::int64_t num, std::int64_t den) {
        const std::int64_t g = std::gcd(num, den);
        return {num / g, den / g};
    }
    friend Fraction operator+(Fraction a, Fraction b) { return of(a.num * b.den + b.num * a.den, a.den * b.den); }
    Fraction half() const { return of(num, den * 2); }
    friend bool operator==(const Fraction&, const Fraction&) = default;
};

using RefPoint = std::pair<Fraction, Fraction>;

struct RefInstruction {
    std::string location;
    char kind = 'a'; // 'a'bsolute, 'o'ffset, 'm'idpoint
    std::string first;
    std::string second;
    std::int64_t dx = 0;
    std::int64_t dy = 0;
};

std::vector<RefInstruction> referenceParse(const std::string& text) {
    static const std::regex absolute(R"(^([A-Z]+) is at ([+-]?\d+),([+-]?\d+)$)");
    static const std::regex offset(R"(^([A-Z]+) is ([+-]?\d+),([+-]?\d+) from ([A-Z]+)$)");
    static const std::regex between(R"(^([A-Z]+) is between ([A-Z]+) and ([A-Z]+)$)");
    std::vector<RefInstruction> result;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::smatch m;
        if (std::regex_match(line, m, absolute)) {
            result.push_back({m[1], 'a', "", "", std::stoll(m[2]), std::stoll(m[3])});
        } else if (std::regex_match(line, m, offset)) {
            result.push_back({m[1], 'o', m[4], "", std::stoll(m[2]), std::stoll(m[3])});
        } else if (std::regex_match(line, m, between)) {
            result.push_back({m[1], 'm', m[2], m[3], 0, 0});
        } else {
            CHECK(line.empty());
        }
    }
    return result;
}

struct RefResult {
    std::optional<RefPoint> target;
    bool conflict = false;
};

RefResult referenceLocate(const std::string& text, const std::string& target) {
    const std::vector<RefInstruction> instructions = referenceParse(text);
    // Dependency closure by repeated expansion.
    std::set<std::string> closure{target};
    for (bool grew = true; grew;) {
        grew = false;
        for (const RefInstruction& instruction : instructions) {
            if (closure.contains(instruction.location)) {
                for (const std::string& dependency : {instruction.first, instruction.second}) {
                    if (!dependency.empty() && closure.insert(dependency).second) {
                        grew = true;
                    }
                }
            }
        }
    }
    // Passes over every closure instruction until nothing new is determined; one extra pass checks all.
    std::map<std::string, RefPoint> known;
    RefResult result;
    for (bool changed = true; changed;) {
        changed = false;
        for (const RefInstruction& instruction : instructions) {
            if (!closure.contains(instruction.location)) {
                continue;
            }
            std::optional<RefPoint> value;
            if (instruction.kind == 'a') {
                value = RefPoint{{instruction.dx, 1}, {instruction.dy, 1}};
            } else if (instruction.kind == 'o' && known.contains(instruction.first)) {
                const RefPoint& base = known.at(instruction.first);
                value = RefPoint{base.first + Fraction{instruction.dx, 1}, base.second + Fraction{instruction.dy, 1}};
            } else if (instruction.kind == 'm' && known.contains(instruction.first) && known.contains(instruction.second)) {
                const RefPoint& a = known.at(instruction.first);
                const RefPoint& b = known.at(instruction.second);
                value = RefPoint{(a.first + b.first).half(), (a.second + b.second).half()};
            }
            if (!value) {
                continue;
            }
            const auto [entry, inserted] = known.emplace(instruction.location, *value);
            changed = changed || inserted;
            result.conflict = result.conflict || entry->second != *value;
        }
    }
    if (known.contains(target)) {
        result.target = known.at(target);
    }
    return result;
}

bool sameValue(const Dyadic& value, const Fraction& expected) {
    return expected.den == (std::int64_t{1} << value.exponent()) && expected.num == value.numerator();
}

bool samePoint(const Point& point, const RefPoint& expected) {
    return sameValue(point.x, expected.first) && sameValue(point.y, expected.second);
}

// ---- Fixed cases ----

void testExample() {
    CHECK(locateIn(exampleText) == "10185,13797");
    const RefResult reference = referenceLocate(exampleText, "SHOVEL");
    CHECK(!reference.conflict && reference.target && samePoint(day07::locate(parseText(exampleText), "SHOVEL"),
                                                               *reference.target));
    // G depends on the undefined H: unresolvable, and irrelevant to SHOVEL.
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, "G"));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, "H"));
    CHECK(locateIn(exampleText, "D") == "10501,13717"); // midpoint of E (10379,13888) and B (10623,13546)

    const day07::Document document = parseText(exampleText);
    CHECK(document.instructions.size() == 8);
    CHECK(document.names.size() == 9); // A B C D E G H SHOVEL F
    CHECK(document.instructions[4].kind == day07::Kind::Offset && document.instructions[4].dx == 0 &&
          document.instructions[4].dy == 0);
}

void testInstructions() {
    // Absolute positions and offsets: positive, negative, zero, explicit '+', negative zero.
    CHECK(locateIn("SHOVEL is at 3,-4") == "3,-4");
    CHECK(locateIn("SHOVEL is at +3,-0") == "3,0");
    CHECK(locateIn("SHOVEL is at -0,+0") == "0,0");
    CHECK(locateIn("A is at 10,10\nSHOVEL is +5,-15 from A") == "15,-5");
    CHECK(locateIn("A is at 10,10\nSHOVEL is -0,+0 from A") == "10,10");
    CHECK(locateIn("A is at 10,10\nSHOVEL is 7,3 from A") == "17,13"); // unsigned offsets too
    CHECK(locateIn("A is at 10,10\nSHOVEL is 007,-03 from A") == "17,7"); // leading zeros are plain numbers

    // Midpoints, nested midpoints, a midpoint of a location with itself.
    CHECK(locateIn("A is at 0,0\nB is at 10,-20\nSHOVEL is between A and B") == "5,-10");
    CHECK(locateIn("A is at 0,0\nB is at 8,8\nC is between A and B\nSHOVEL is between C and B") == "6,6");
    CHECK(locateIn("A is at 3,5\nSHOVEL is between A and A") == "3,5");

    // Arbitrary order and shared dependencies.
    CHECK(locateIn("SHOVEL is between L and R\nR is +4,+0 from BASE\nL is -4,+0 from BASE\nBASE is at 1,1") == "1,1");
    CHECK(locateIn("D is between B and C\nSHOVEL is between D and A\nC is 0,6 from A\nB is 6,0 from A\nA is at 0,0") ==
          "3/2,3/2"); // D = (3, 3)
}

void testFractions() {
    // Exact fractions instead of truncation, including results that become integral again.
    CHECK(locateIn("A is at 0,0\nB is at 1,-1\nSHOVEL is between A and B") == "1/2,-1/2");
    CHECK(locateIn("A is at 0,0\nB is at 1,1\nC is between A and B\nD is +1,+1 from C\nSHOVEL is between C and D") ==
          "1,1"); // C = 1/2, D = 3/2
    CHECK(locateIn("A is at -1,0\nB is at 0,0\nC is between A and B\nSHOVEL is between C and A") == "-3/4,0");
    CHECK_THROWS(std::invalid_argument, locateIn("SHOVEL is at 1/2,0")); // inputs are integers
}

void testDefinitionsAndCycles() {
    // Several definitions: unresolvable ones are skipped, consistent ones agree, regardless of order.
    CHECK(locateIn("SHOVEL is +1,+1 from NOWHERE\nSHOVEL is at 4,4") == "4,4");
    CHECK(locateIn("SHOVEL is at 4,4\nSHOVEL is +1,+1 from NOWHERE") == "4,4");
    CHECK(locateIn("A is at 1,1\nSHOVEL is +3,+3 from A\nSHOVEL is at 4,4\nSHOVEL is between A and B\nB is at 7,7") ==
          "4,4");
    const day07::Document document = parseText("SHOVEL is at 4,4\nSHOVEL is +1,+1 from NOWHERE\nSHOVEL is at 4,4");
    CHECK(document.instructions.size() == 3); // nothing overwritten

    // Unrelated undefined references, cycles and even conflicts outside SHOVEL's dependencies are ignored.
    CHECK(locateIn("P is +1,+0 from Q\nQ is +1,+0 from P\nSHOVEL is at 2,3\nX is +0,+0 from UNDEFINED") == "2,3");
    CHECK(locateIn("Z is at 0,0\nZ is at 1,1\nSHOVEL is at 2,3") == "2,3");

    // Cycles inside the dependencies: resolved through another definition, consistent or not.
    CHECK(locateIn("X is at 0,0\nY is +1,+0 from X\nX is -1,+0 from Y\nSHOVEL is +0,+5 from Y") == "1,5");
    CHECK_THROWS(std::invalid_argument, locateIn("X is at 0,0\nY is +1,+0 from X\nX is +1,+0 from Y\nSHOVEL is +0,+5 from Y"));
    CHECK(locateIn("A is at 1,1\nA is +0,+0 from A\nA is between A and A\nSHOVEL is +1,+1 from A") == "2,2");
    CHECK_THROWS(std::invalid_argument, locateIn("A is at 1,1\nA is +1,+0 from A\nSHOVEL is +1,+1 from A"));

    // Missing or unresolved target.
    CHECK_THROWS(std::invalid_argument, locateIn("A is at 1,1"));                                 // never mentioned
    CHECK_THROWS(std::invalid_argument, locateIn("A is +1,+1 from SHOVEL"));                      // only referenced
    CHECK_THROWS(std::invalid_argument, locateIn("SHOVEL is +1,+1 from A\nA is between B and C\nB is at 0,0")); // C undefined
    CHECK_THROWS(std::invalid_argument, locateIn("SHOVEL is +1,+1 from A\nA is -1,-1 from SHOVEL")); // cycle, no anchor

    // Conflicting definitions of the target or of a dependency.
    CHECK_THROWS(std::invalid_argument, locateIn("SHOVEL is at 1,1\nSHOVEL is at 1,2"));
    CHECK_THROWS(std::invalid_argument, locateIn("A is at 0,0\nA is at 2,0\nB is at 0,0\nSHOVEL is between A and B"));
    CHECK_THROWS(std::invalid_argument, locateIn("A is at 0,0\nB is at 1,0\nC is between A and B\nC is at 0,0\n"
                                                 "SHOVEL is +0,+0 from C")); // 1/2 differs from 0: no rounding
}

void testArithmeticBoundaries() {
    const std::string max = "9223372036854775807";
    const std::string min = "-9223372036854775808";
    CHECK(locateIn("SHOVEL is at " + max + "," + min) == max + "," + min);
    CHECK(locateIn("A is at " + max + ",0\nSHOVEL is +0,-0 from A") == max + ",0");
    CHECK(locateIn("A is at 9223372036854775806,-9223372036854775807\nSHOVEL is +1,-1 from A") == max + "," + min);
    CHECK_THROWS(std::overflow_error, locateIn("A is at " + max + ",0\nSHOVEL is +1,+0 from A"));
    CHECK_THROWS(std::overflow_error, locateIn("A is at 0," + min + "\nSHOVEL is +0,-1 from A"));
    CHECK(locateIn("A is at " + max + ",0\nB is at 0,0\nSHOVEL is between A and B") == max + "/2,0");
    CHECK_THROWS(std::overflow_error, locateIn("A is at " + max + ",0\nB is at 1,0\nSHOVEL is between A and B"));
    CHECK_THROWS(std::invalid_argument, locateIn("SHOVEL is at 9223372036854775808,0"));
    CHECK_THROWS(std::invalid_argument, locateIn("SHOVEL is at 0,-9223372036854775809"));
    CHECK_THROWS(std::invalid_argument, locateIn("A is at 0,0\nSHOVEL is +9223372036854775808,0 from A"));

    // Precision: 62 nested halvings are representable, 63 are not.
    // C_i = (A + C_{i-1}) / 2 with A = 0 and C_{-1} = B = 1, so C_i = 2^-(i+1).
    const auto nameOf = [](int i) {
        return std::string{'C', static_cast<char>('A' + i / 26), static_cast<char>('A' + i % 26)};
    };
    std::string chain = "A is at 0,0\nB is at 1,0\n";
    std::string previous = "B";
    for (int i = 0; i < 63; ++i) {
        chain += nameOf(i) + " is between A and " + previous + "\n";
        previous = nameOf(i);
    }
    CHECK(locateIn(chain, nameOf(61)) == "1/4611686018427387904,0"); // 2^-62
    CHECK_THROWS(std::overflow_error, locateIn(chain, nameOf(62)));    // 2^-63
}

void testParsing() {
    CHECK(locateIn("A is at 1,2\r\nSHOVEL is +1,+1 from A\r\n") == "2,3");
    CHECK(locateIn("\nA is at 1,2\n\nSHOVEL is +1,+1 from A") == "2,3"); // blank lines, no trailing newline
    CHECK(locateIn(exampleText.substr(0, exampleText.size() - 1)) == "10185,13797");

    for (const char* text : {"", "\n", "\r\n\r\n"}) {
        CHECK_THROWS(std::invalid_argument, parseText(text));
    }
    for (const char* text : {"A is at 1", "A is at 1,2,3", "a is at 1,2", "A1 is at 1,2", "A is at 1, 2", "A  is at 1,2",
                             " A is at 1,2", "A is at 1,2 ", "A is at 1,2 extra", "A is 1,2 from", "A is 1,2 form B",
                             "A is 1,2 from b", "A is between B", "A is between B or C", "A is between B and",
                             "A is between and C", "A is at +-1,2", "A is at ++1,2", "A is at -,2", "A is at +,2",
                             "A is at ,2", "A is at 1,", "A is at 1.5,2", "A is at 1e3,2", "A is at 0x10,2", "A IS AT 1,2",
                             "A is at\t1,2", "A is  at 1,2", "A is between B and C and D", "is at 1,2", "A at 1,2",
                             "A is 1,2 from B C"}) {
        CHECK_THROWS(std::invalid_argument, parseText(text));
    }
}

// ---- Generated documents with known coordinates ----

struct Generated {
    std::vector<std::string> lines;
    std::vector<std::string> names;  // locations with known positions
    std::vector<RefPoint> truth;     // truth[i] is the position of names[i]
};

std::string signedText(std::int64_t value, std::mt19937_64& generator) {
    if (value == 0) {
        return generator() % 2 == 0 ? "+0" : "-0";
    }
    return (value > 0 && generator() % 3 != 0 ? "+" : "") + std::to_string(value);
}

std::string randomName(std::mt19937_64& generator, std::set<std::string>& used) {
    while (true) {
        std::string name;
        for (std::size_t length = 1 + generator() % 6; name.size() < length;) {
            name += static_cast<char>('A' + generator() % 26);
        }
        if (used.insert(name).second) {
            return name;
        }
    }
}

// A random dependency DAG in which every location is determined, plus redundant consistent definitions,
// unresolvable definitions, names that are only referenced, and unrelated (possibly conflicting) cycles.
Generated generate(std::mt19937_64& generator, std::size_t count) {
    Generated g;
    std::set<std::string> used;
    const auto pickEarlier = [&](std::size_t i) { return generator() % i; };
    for (std::size_t i = 0; i < count; ++i) {
        g.names.push_back(randomName(generator, used));
        const std::string& name = g.names.back();
        const unsigned choice = i < 2 ? 0 : static_cast<unsigned>(generator() % 7);
        if (choice == 0) {
            const std::int64_t x = static_cast<std::int64_t>(generator() % 2'000'001) - 1'000'000;
            const std::int64_t y = static_cast<std::int64_t>(generator() % 2'000'001) - 1'000'000;
            g.truth.push_back({{x, 1}, {y, 1}});
            g.lines.push_back(name + " is at " + signedText(x, generator) + "," + signedText(y, generator));
            continue;
        }
        const std::size_t a = pickEarlier(i);
        const std::size_t b = pickEarlier(i);
        const RefPoint mid{(g.truth[a].first + g.truth[b].first).half(), (g.truth[a].second + g.truth[b].second).half()};
        if (choice <= 3 && mid.first.den <= (1 << 16) && mid.second.den <= (1 << 16)) {
            g.truth.push_back(mid);
            g.lines.push_back(name + " is between " + g.names[a] + " and " + g.names[b]);
        } else {
            const std::int64_t dx = static_cast<std::int64_t>(generator() % 1001) - 500;
            const std::int64_t dy = static_cast<std::int64_t>(generator() % 1001) - 500;
            g.truth.push_back({g.truth[a].first + Fraction{dx, 1}, g.truth[a].second + Fraction{dy, 1}});
            g.lines.push_back(name + " is " + signedText(dx, generator) + "," + signedText(dy, generator) + " from " +
                              g.names[a]);
        }
    }
    const std::string undefined = randomName(generator, used);
    for (std::size_t extra = 0; extra < count / 2; ++extra) {
        const std::size_t i = generator() % count;
        const std::size_t j = generator() % count;
        const RefPoint& p = g.truth[i];
        const RefPoint& q = g.truth[j];
        switch (generator() % 4) {
        case 0: // consistent offset in either direction (may close a cycle)
            if (p.first.den == q.first.den && p.second.den == q.second.den) {
                const Fraction dx = p.first + Fraction{-q.first.num, q.first.den};
                const Fraction dy = p.second + Fraction{-q.second.num, q.second.den};
                if (dx.den == 1 && dy.den == 1) {
                    g.lines.push_back(g.names[i] + " is " + signedText(dx.num, generator) + "," +
                                      signedText(dy.num, generator) + " from " + g.names[j]);
                }
            }
            break;
        case 1: // consistent absolute
            if (p.first.den == 1 && p.second.den == 1) {
                g.lines.push_back(g.names[i] + " is at " + signedText(p.first.num, generator) + "," +
                                  signedText(p.second.num, generator));
            }
            break;
        case 2: // unresolvable, possibly even inconsistent: never fires
            g.lines.push_back(g.names[i] + " is between " + g.names[j] + " and " + undefined);
            g.lines.push_back(g.names[i] + " is +1,+1 from " + undefined);
            break;
        default: { // unrelated cycle without an anchor, and an unrelated conflict
            const std::string p1 = randomName(generator, used);
            const std::string p2 = randomName(generator, used);
            g.lines.push_back(p1 + " is +1,+0 from " + p2);
            g.lines.push_back(p2 + " is +1,+0 from " + p1);
            const std::string z = randomName(generator, used);
            g.lines.push_back(z + " is at 0,0");
            g.lines.push_back(z + " is at 1,1");
            g.lines.push_back(z + " is +0,+0 from " + g.names[j]); // uses a real location; nothing depends on z
            break;
        }
        }
    }
    return g;
}

std::string join(const std::vector<std::string>& lines, const std::string& lineEnd) {
    std::string text;
    for (const std::string& line : lines) {
        text += line + lineEnd;
    }
    return text;
}

void testGenerated() {
    std::mt19937_64 generator(7);
    for (int sample = 0; sample < 60; ++sample) {
        Generated g = generate(generator, 5 + generator() % 120);
        std::shuffle(g.lines.begin(), g.lines.end(), generator);
        const std::string text = join(g.lines, sample % 3 == 0 ? "\r\n" : "\n");
        const day07::Document document = parseText(text);
        for (int t = 0; t < 8; ++t) {
            const std::size_t i = generator() % g.names.size();
            const Point position = day07::locate(document, g.names[i]);
            CHECK(samePoint(position, g.truth[i]));
            const RefResult reference = referenceLocate(text, g.names[i]);
            CHECK(!reference.conflict && reference.target && samePoint(position, *reference.target));
        }

        // Reordering preserves every answer.
        const std::size_t target = generator() % g.names.size();
        std::vector<std::string> reordered = g.lines;
        std::shuffle(reordered.begin(), reordered.end(), generator);
        CHECK(samePoint(day07::locate(parseText(join(reordered, "\n")), g.names[target]), g.truth[target]));

        // Consistent renaming preserves the answer: every name gets a fresh, distinct name.
        std::set<std::string> used;
        std::map<std::string, std::string> rename;
        const std::regex name("[A-Z]+");
        std::string renamed;
        for (const std::string& line : g.lines) {
            std::string out;
            std::size_t last = 0;
            for (auto it = std::sregex_iterator(line.begin(), line.end(), name); it != std::sregex_iterator(); ++it) {
                std::string word = it->str();
                if (word != "is" && word != "at") {
                    auto [entry, inserted] = rename.try_emplace(word, "");
                    if (inserted) {
                        entry->second = "Q" + randomName(generator, used);
                    }
                    word = entry->second;
                }
                out += line.substr(last, static_cast<std::size_t>(it->position()) - last) + word;
                last = static_cast<std::size_t>(it->position() + it->length());
            }
            renamed += out + line.substr(last) + "\n";
        }
        CHECK(samePoint(day07::locate(parseText(renamed), rename.at(g.names[target])), g.truth[target]));

        // A conflicting definition of the target is detected by both evaluators.
        const RefPoint& p = g.truth[target];
        const std::string conflicting =
            text + g.names[target] + " is at " + std::to_string(p.first.num / p.first.den + 1) + ",0\n";
        CHECK_THROWS(std::invalid_argument, day07::locate(parseText(conflicting), g.names[target]));
        CHECK(referenceLocate(conflicting, g.names[target]).conflict);
    }
}

// ---- Part 2: exact linear constraints ----

static_assert(day07::detail::gcd(day07::detail::magnitude(int64Min), 6) == 2);
static_assert(day07::Rational::of(int64Min, 2) == day07::Rational{-4611686018427387904, 1});
static_assert(day07::Rational::of(-6, 4) == day07::Rational{-3, 2});
static_assert(day07::Rational::of(0, 5) == day07::Rational{0, 1});

void testCombine() {
    using day07::detail::combine;
    std::uint64_t peak = 0;
    CHECK(combine(1, 0, -1, int64Min, peak) == int64Min); // 0 - (-1)(-2^63): the product 2^63 is fine
    CHECK(peak == std::uint64_t{1} << 63);
    CHECK(combine(1, int64Max, 1, int64Max, peak) == 0);
    CHECK(combine(2, -4611686018427387904, 0, 5, peak) == int64Min);
    CHECK(combine(-1, int64Max, 1, 1, peak) == int64Min);
    CHECK(combine(2, int64Max, 2, int64Max - 1, peak) == 2); // products just below 2^64 are fine
    CHECK(combine(-1, 0, 1, -7, peak) == 7);
    CHECK_THROWS(std::overflow_error, combine(1, int64Max, -1, 1, peak));
    CHECK_THROWS(std::overflow_error, combine(-1, int64Max, 1, 2, peak));
    CHECK_THROWS(std::overflow_error, combine(1, 0, 1, int64Min, peak));       // -(-2^63)
    CHECK_THROWS(std::overflow_error, combine(4, int64Max, 4, int64Max, peak)); // a product reaches 2^65
    CHECK_THROWS(std::overflow_error, day07::detail::checkedNegate(int64Min));
    CHECK(day07::detail::checkedNegate(-int64Max) == int64Max);
}

std::string solveIn(const std::string& text, const std::string& target = "X") {
    std::ostringstream out;
    out << day07::locateConstrained(parseText(text), target);
    return out.str();
}

day07::ConstraintStatistics statisticsOf(const std::string& text, const std::string& target = "X") {
    const day07::Document document = parseText(text);
    return day07::solveConstraints(document, *document.find(target)).statistics;
}

// Reference rationals: reduced, positive denominator, every product checked against a generous range.
struct Q {
    std::int64_t n = 0;
    std::int64_t d = 1;
    friend bool operator==(const Q&, const Q&) = default;
};

std::int64_t guardedProduct(std::int64_t a, std::int64_t b) {
    if (std::abs(static_cast<double>(a) * static_cast<double>(b)) > 1e18) {
        throw std::logic_error("reference arithmetic out of range");
    }
    return a * b;
}

Q makeQ(std::int64_t n, std::int64_t d) {
    if (d < 0) {
        n = -n;
        d = -d;
    }
    const std::int64_t g = std::gcd(n, d);
    return {n / g, d / g};
}

Q operator+(Q a, Q b) { return makeQ(guardedProduct(a.n, b.d) + guardedProduct(b.n, a.d), guardedProduct(a.d, b.d)); }
Q operator-(Q a, Q b) { return a + Q{-b.n, b.d}; }
Q operator*(Q a, Q b) { return makeQ(guardedProduct(a.n, b.n), guardedProduct(a.d, b.d)); }
Q operator/(Q a, Q b) { return makeQ(guardedProduct(a.n, b.d), guardedProduct(a.d, b.n)); }

std::string qText(Q value) { return std::to_string(value.n) + (value.d == 1 ? "" : "/" + std::to_string(value.d)); }

// The target's component, found by repeated expansion over the regex-parsed instructions, as a dense
// matrix: one column per location (alphabetical), then the x and y right-hand sides.
struct RefSystem {
    std::vector<std::string> variables;
    std::vector<std::vector<Q>> rows;
};

RefSystem referenceSystem(const std::string& document, const std::string& target) {
    const std::vector<RefInstruction> instructions = referenceParse(document);
    const auto namesOf = [](const RefInstruction& instruction) {
        std::vector<std::string> names{instruction.location};
        for (const std::string& name : {instruction.first, instruction.second}) {
            if (!name.empty()) {
                names.push_back(name);
            }
        }
        return names;
    };
    std::set<std::string> component{target};
    for (bool grew = true; grew;) {
        grew = false;
        for (const RefInstruction& instruction : instructions) {
            const std::vector<std::string> names = namesOf(instruction);
            if (std::any_of(names.begin(), names.end(), [&](const std::string& n) { return component.contains(n); })) {
                for (const std::string& name : names) {
                    grew = component.insert(name).second || grew;
                }
            }
        }
    }
    RefSystem system;
    system.variables.assign(component.begin(), component.end());
    const auto column = [&](const std::string& name) {
        return static_cast<std::size_t>(std::lower_bound(system.variables.begin(), system.variables.end(), name) -
                                        system.variables.begin());
    };
    const std::size_t width = system.variables.size();
    for (const RefInstruction& instruction : instructions) {
        if (!component.contains(instruction.location)) {
            continue;
        }
        std::vector<Q> row(width + 2);
        const auto add = [&](const std::string& name, std::int64_t c) { row[column(name)] = row[column(name)] + Q{c, 1}; };
        add(instruction.location, instruction.kind == 'm' ? 2 : 1);
        if (instruction.kind != 'a') {
            add(instruction.first, -1);
        }
        if (instruction.kind == 'm') {
            add(instruction.second, -1);
        } else {
            row[width] = {instruction.dx, 1};
            row[width + 1] = {instruction.dy, 1};
        }
        system.rows.push_back(row);
    }
    return system;
}

struct RefSolution {
    std::size_t variables = 0;
    std::size_t equations = 0;
    std::size_t rank = 0;
    bool consistent = true;
    std::optional<std::string> target; // "x,y" when every solution agrees on it
};

// Dense Gauss-Jordan elimination to reduced row echelon form. The target is fixed exactly when its column is
// a pivot whose row has no entry in any free column, i.e. when every null-space vector is zero there.
RefSolution referenceSolve(const std::string& document, const std::string& target) {
    RefSystem system = referenceSystem(document, target);
    std::vector<std::vector<Q>>& m = system.rows;
    const std::size_t width = system.variables.size();
    RefSolution result{width, m.size()};
    std::vector<std::size_t> pivotColumns;
    for (std::size_t c = 0; c < width && result.rank < m.size(); ++c) {
        std::size_t p = result.rank;
        while (p < m.size() && m[p][c].n == 0) {
            ++p;
        }
        if (p == m.size()) {
            continue;
        }
        std::swap(m[p], m[result.rank]);
        std::vector<Q>& pivot = m[result.rank];
        const Q scale = pivot[c];
        for (Q& entry : pivot) {
            entry = entry / scale;
        }
        for (std::size_t i = 0; i < m.size(); ++i) {
            if (i != result.rank && m[i][c].n != 0) {
                const Q factor = m[i][c];
                for (std::size_t k = 0; k < width + 2; ++k) {
                    m[i][k] = m[i][k] - factor * pivot[k];
                }
            }
        }
        pivotColumns.push_back(c);
        ++result.rank;
    }
    for (std::size_t i = result.rank; i < m.size(); ++i) {
        result.consistent = result.consistent && m[i][width].n == 0 && m[i][width + 1].n == 0;
    }
    const std::size_t t = static_cast<std::size_t>(
        std::find(system.variables.begin(), system.variables.end(), target) - system.variables.begin());
    for (std::size_t k = 0; k < pivotColumns.size(); ++k) {
        if (pivotColumns[k] != t) {
            continue;
        }
        bool fixed = true;
        for (std::size_t c = 0; c < width; ++c) {
            const bool free = std::find(pivotColumns.begin(), pivotColumns.end(), c) == pivotColumns.end();
            fixed = fixed && (!free || m[k][c].n == 0);
        }
        if (fixed) {
            result.target = qText(m[k][width]) + "," + qText(m[k][width + 1]);
        }
    }
    return result;
}

// Bidirectional single-unknown propagation: any equation with exactly one unknown location is solved for it.
bool referencePropagates(const std::string& document, const std::string& target) {
    const RefSystem system = referenceSystem(document, target);
    const std::size_t width = system.variables.size();
    std::vector<std::optional<std::pair<Q, Q>>> known(width);
    for (bool changed = true; changed;) {
        changed = false;
        for (const std::vector<Q>& row : system.rows) {
            std::vector<std::size_t> unknown;
            for (std::size_t c = 0; c < width; ++c) {
                if (row[c].n != 0 && !known[c]) {
                    unknown.push_back(c);
                }
            }
            if (unknown.size() != 1) {
                continue;
            }
            Q x = row[width];
            Q y = row[width + 1];
            for (std::size_t c = 0; c < width; ++c) {
                if (row[c].n != 0 && known[c]) {
                    x = x - row[c] * known[c]->first;
                    y = y - row[c] * known[c]->second;
                }
            }
            known[unknown[0]] = {x / row[unknown[0]], y / row[unknown[0]]};
            changed = true;
        }
    }
    const std::size_t t = static_cast<std::size_t>(
        std::find(system.variables.begin(), system.variables.end(), target) - system.variables.begin());
    return known[t].has_value();
}

bool forwardResolves(const std::string& document, const std::string& target) {
    try {
        day07::locate(parseText(document), target);
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    }
}

void testConstraintExample() {
    const std::string example = "M is at 10,20\nM is between A and B\nB is +4,-6 from A\n";
    CHECK(solveIn(example, "A") == "8,23");
    CHECK(solveIn(example, "B") == "12,17");
    CHECK(solveIn(example, "M") == "10,20");
    // Neither forward evaluation nor single-unknown propagation can find A or B.
    for (const char* name : {"A", "B"}) {
        CHECK(!forwardResolves(example, name));
        CHECK(!referencePropagates(example, name));
        CHECK(referenceSolve(example, name).target == solveIn(example, name));
    }
    const day07::ConstraintStatistics s = statisticsOf(example, "A");
    CHECK(s.variables == 3 && s.equations == 3 && s.rank == 3 && s.freeVariables() == 0);

    // The Part 1 example is consistent, so both parts agree on SHOVEL; G and H stay free.
    CHECK(solveIn(exampleText, "SHOVEL") == locateIn(exampleText));
    CHECK(solveIn(exampleText, "D") == "10501,13717");
    CHECK_THROWS(std::invalid_argument, solveIn(exampleText, "G"));
    CHECK_THROWS(std::invalid_argument, solveIn(exampleText, "H"));
    CHECK_THROWS(std::invalid_argument, solveIn(exampleText, "X")); // never mentioned
}

void testConstraintSystems() {
    // Forward-evaluable systems.
    CHECK(solveIn("A is at 1,2\nX is +1,-1 from A") == "2,1");
    CHECK(solveIn("A is at 0,0\nB is at 8,8\nC is between A and B\nX is between C and B") == "6,6");

    // Reverse inference: X is only referenced.
    CHECK(solveIn("A is +1,+1 from X\nA is at 5,5") == "4,4");
    CHECK(solveIn("M is at 10,20\nM is between X and B\nB is at 12,17") == "8,23");
    CHECK(solveIn("SHOVEL is at 4,4\nSHOVEL is +1,+1 from X") == "3,3");

    // Multiple consistent definitions and redundant equations, including a consistent cycle.
    CHECK(solveIn("X is at 1,1\nX is at 1,1\nX is +1,+1 from A\nA is at 0,0\nA is between X and B\nB is at -1,-1") ==
          "1,1");
    CHECK(solveIn("A is at 0,0\nB is +1,+0 from A\nA is -1,+0 from B\nX is between A and B") == "1/2,0");
    const day07::ConstraintStatistics redundant = statisticsOf("X is at 1,1\nX is at 1,1\nA is +0,+0 from X");
    CHECK(redundant.variables == 2 && redundant.equations == 3 && redundant.rank == 2);

    // Contradictions anywhere in the target's component, even when the target itself is fixed directly.
    CHECK_THROWS(std::invalid_argument, solveIn("X is at 0,0\nX is at 1,0"));
    CHECK_THROWS(std::invalid_argument, solveIn("A is +1,+0 from B\nB is +1,+0 from A\nX is at 0,0\nX is +0,+0 from A"));
    CHECK_THROWS(std::invalid_argument, solveIn("A is at 0,0\nB is at 1,0\nC is between A and B\nC is at 0,0\nX is +0,+0 from C"));
    CHECK_THROWS(std::invalid_argument, solveIn("X is at 1,1\nX is +1,+0 from X")); // 0 = (1, 0)

    // Cycles with a non-dyadic solution: C = (A + X) / 2, X = (C + D) / 2.
    const std::string third = "A is at 1,-2\nD is at 0,0\nC is between A and X\nX is between C and D";
    CHECK(solveIn(third) == "1/3,-2/3");
    CHECK(solveIn(third, "C") == "2/3,-4/3");
    CHECK(!forwardResolves(third, "X") && !referencePropagates(third, "X"));

    // Underdetermined: P and Q are free, but X = (P + Q) / 2 = M.
    const std::string partial = "M is at 4,4\nM is between P and Q\nA is +3,+0 from P\nB is -3,+0 from Q\nX is between A and B";
    CHECK(solveIn(partial) == "4,4");
    const day07::ConstraintStatistics s = statisticsOf(partial);
    CHECK(s.variables == 6 && s.equations == 5 && s.rank == 5 && s.freeVariables() == 1);
    for (const char* name : {"P", "Q", "A", "B"}) { // pivots that still depend on the free variable
        CHECK_THROWS(std::invalid_argument, solveIn(partial, name));
        CHECK(!referenceSolve(partial, name).target);
    }
    CHECK_THROWS(std::invalid_argument, solveIn("X is +1,+1 from A"));
    CHECK_THROWS(std::invalid_argument, solveIn("A is between X and B\nB is at 0,0"));
    CHECK_THROWS(std::invalid_argument, solveIn("X is between X and X")); // a zero row determines nothing

    // Unrelated components are never examined, even when free or contradictory.
    CHECK(solveIn("X is at 1,1\nP is +1,+0 from Q\nZ is at 0,0\nZ is at 1,1\nW is +1,+0 from W") == "1,1");

    // Fractions: intermediate, final, negative, and fractions that become integral again.
    CHECK(solveIn("A is at 0,0\nB is at 1,0\nC is between A and B\nX is +1,+0 from C") == "3/2,0");
    CHECK(solveIn("A is at 0,0\nB is at 1,1\nC is between A and B\nD is +1,+1 from C\nX is between C and D") == "1,1");
    CHECK(solveIn("A is at -1,0\nB is at 0,0\nC is between A and B\nX is between C and A") == "-3/4,0");

    // Repeated locations within one equation, and zero rows.
    CHECK(solveIn("X is between X and A\nA is at 2,-3") == "2,-3");   // X - A = 0
    CHECK(solveIn("A is between X and X\nA is at 1,1") == "1,1");     // 2A - 2X = 0, normalized
    CHECK(solveIn("X is between A and A\nA is at -7,7") == "-7,7");   // 2X - 2A = 0
    CHECK(solveIn("X is at 1,1\nX is between X and X\nX is +0,-0 from X") == "1,1");

    // Order and names do not matter.
    CHECK(solveIn("B is +4,-6 from A\nM is between B and A\nM is at 10,20", "A") == "8,23");
    CHECK(solveIn("NEW is +4,-6 from OLD\nMID is between OLD and NEW\nMID is at 10,20", "OLD") == "8,23");
}

void testConstraintArithmetic() {
    const std::string max = "9223372036854775807";
    const std::string min = "-9223372036854775808";
    CHECK(solveIn("X is at " + max + "," + min) == max + "," + min);
    CHECK(solveIn("X is at " + min + ",0\nX is at " + min + ",0") == min + ",0");
    CHECK(solveIn("A is at " + min + ",0\nX is between A and A") == min + ",0");
    CHECK(solveIn("A is at " + max + ",0\nB is at 0,0\nX is between A and B") == max + "/2,0");
    CHECK(solveIn("A is at 9223372036854775806,-9223372036854775807\nX is +1,-1 from A") == max + "," + min);
    CHECK_THROWS(std::overflow_error, solveIn("A is at " + max + ",0\nX is +1,+0 from A"));
    CHECK_THROWS(std::overflow_error, solveIn("A is " + min + ",0 from X\nA is at 0,0")); // X = 2^63
    // The exact answer 2^62 fits, but the equation 2X = 2^63 does not: rejected, never wrapped.
    CHECK_THROWS(std::overflow_error, solveIn("A is at " + max + ",0\nB is at 1,0\nX is between A and B"));

    // Coefficient growth: C_i = (A + C_{i-1}) / 2 with A = 0, C_{-1} = B = 1, so C_i = 2^-(i+1).
    const auto nameOf = [](int i) {
        return std::string{'C', static_cast<char>('A' + i / 26), static_cast<char>('A' + i % 26)};
    };
    std::string chain = "A is at 0,0\nB is at 1,0\n";
    std::string previous = "B";
    for (int i = 0; i < 63; ++i) {
        chain += nameOf(i) + " is between A and " + previous + "\n";
        previous = nameOf(i);
    }
    CHECK(solveIn(chain, nameOf(61)) == "1/4611686018427387904,0"); // 2^-62
    CHECK_THROWS(std::overflow_error, solveIn(chain, nameOf(62)));    // 2^-63
}

// Random consistent systems built around known positions. Every equation holds for the known positions,
// but whether a location is uniquely determined depends on which anchors happen to be present.
struct System {
    std::vector<std::string> lines;
    std::vector<std::string> names;
    std::vector<std::pair<Q, Q>> truth;
};

System generateSystem(std::mt19937_64& generator) {
    System s;
    std::set<std::string> used;
    const std::int64_t denominator = std::array<std::int64_t, 4>{1, 2, 3, 6}[generator() % 4];
    const auto coordinate = [&] { return makeQ(static_cast<std::int64_t>(generator() % 25) - 12, denominator); };
    const auto addLocation = [&](std::pair<Q, Q> position) {
        s.names.push_back(randomName(generator, used));
        s.truth.push_back(position);
        return s.names.size() - 1;
    };
    for (std::size_t i = 0, n = 2 + generator() % 8; i < n; ++i) {
        addLocation({coordinate(), coordinate()});
    }
    const auto pick = [&] { return static_cast<std::size_t>(generator() % s.names.size()); };
    const std::size_t attempts = 2 + generator() % (3 * s.names.size());
    for (std::size_t attempt = 0; attempt < attempts; ++attempt) {
        switch (generator() % 6) {
        case 0:
        case 1: { // anchor a location at an integral position
            const std::size_t i = pick();
            if (s.truth[i].first.d == 1 && s.truth[i].second.d == 1) {
                s.lines.push_back(s.names[i] + " is at " + signedText(s.truth[i].first.n, generator) + "," +
                                  signedText(s.truth[i].second.n, generator));
            }
            break;
        }
        case 2: { // offset between two locations, or to a new one
            const std::size_t j = pick();
            std::size_t i = pick();
            if (generator() % 3 == 0 && s.names.size() < 16) {
                i = addLocation({s.truth[j].first + Q{static_cast<std::int64_t>(generator() % 21) - 10, 1},
                                 s.truth[j].second + Q{static_cast<std::int64_t>(generator() % 21) - 10, 1}});
            }
            const Q dx = s.truth[i].first - s.truth[j].first;
            const Q dy = s.truth[i].second - s.truth[j].second;
            if (dx.d == 1 && dy.d == 1) {
                s.lines.push_back(s.names[i] + " is " + signedText(dx.n, generator) + "," + signedText(dy.n, generator) +
                                  " from " + s.names[j]);
            }
            break;
        }
        case 3: { // midpoint: an existing location at the exact midpoint, or a new one
            const std::size_t a = pick();
            const std::size_t b = pick();
            const std::pair<Q, Q> middle{(s.truth[a].first + s.truth[b].first) / Q{2, 1},
                                         (s.truth[a].second + s.truth[b].second) / Q{2, 1}};
            std::vector<std::size_t> candidates;
            for (std::size_t c = 0; c < s.names.size(); ++c) {
                if (s.truth[c] == middle) {
                    candidates.push_back(c);
                }
            }
            if (candidates.empty() && s.names.size() < 16) {
                candidates.push_back(addLocation(middle));
            }
            if (!candidates.empty()) {
                s.lines.push_back(s.names[candidates[generator() % candidates.size()]] + " is between " + s.names[a] +
                                  " and " + s.names[b]);
            }
            break;
        }
        case 4: { // a cycle of midpoints: C = (A + X) / 2 and X = (C + D) / 2, so X = (A + 2D) / 3
            const std::size_t a = pick();
            const std::size_t d = pick();
            if (s.names.size() + 2 <= 16) {
                const Q three{3, 1};
                const std::size_t x = addLocation({(s.truth[a].first + s.truth[d].first + s.truth[d].first) / three,
                                                   (s.truth[a].second + s.truth[d].second + s.truth[d].second) / three});
                const std::size_t c = addLocation({(s.truth[a].first + s.truth[x].first) / Q{2, 1},
                                                   (s.truth[a].second + s.truth[x].second) / Q{2, 1}});
                s.lines.push_back(s.names[c] + " is between " + s.names[a] + " and " + s.names[x]);
                s.lines.push_back(s.names[x] + " is between " + s.names[c] + " and " + s.names[d]);
            }
            break;
        }
        default: // repeat an earlier equation
            if (!s.lines.empty()) {
                s.lines.push_back(s.lines[generator() % s.lines.size()]);
            }
            break;
        }
    }
    if (s.lines.empty()) { // keep at least one generated location in the document
        s.lines.push_back(s.names[0] + " is +0,+0 from " + s.names[0]);
    }
    if (generator() % 2 == 0) { // unrelated: a free pair and a contradiction
        const std::string p = randomName(generator, used);
        const std::string q = randomName(generator, used);
        const std::string z = randomName(generator, used);
        s.lines.insert(s.lines.end(), {p + " is +1,+0 from " + q, z + " is at 0,0", z + " is at 1,1"});
    }
    return s;
}

void testGeneratedSystems() {
    std::mt19937_64 generator(2026);
    std::size_t forward = 0, reverse = 0, simultaneous = 0, ambiguous = 0, determinedWithFree = 0, nonDyadic = 0;
    for (int sample = 0; sample < 400; ++sample) {
        System s = generateSystem(generator);
        std::shuffle(s.lines.begin(), s.lines.end(), generator);
        const std::string document = join(s.lines, sample % 3 == 0 ? "\r\n" : "\n");
        const day07::Document parsed = parseText(document);
        for (std::size_t i = 0; i < s.names.size(); ++i) {
            const std::string& name = s.names[i];
            const std::optional<day07::LocationId> id = parsed.find(name);
            if (!id) {
                continue; // generated but never used in an equation
            }
            const RefSolution reference = referenceSolve(document, name);
            CHECK(reference.consistent);
            const day07::ConstraintSolution solution = day07::solveConstraints(parsed, *id);
            CHECK(solution.statistics.variables == reference.variables);
            CHECK(solution.statistics.equations == reference.equations);
            CHECK(solution.statistics.rank == reference.rank);
            CHECK(solution.target.has_value() == reference.target.has_value());
            const std::string truth = qText(s.truth[i].first) + "," + qText(s.truth[i].second);
            if (!reference.target) {
                // The known position is one solution among many: it must not be reported as the answer.
                ++ambiguous;
                CHECK(!forwardResolves(document, name) && !referencePropagates(document, name));
                continue;
            }
            std::ostringstream out;
            out << *solution.target;
            CHECK(out.str() == *reference.target && out.str() == truth);
            const bool viaForward = forwardResolves(document, name);
            const bool viaPropagation = referencePropagates(document, name);
            CHECK(!viaForward || viaPropagation); // forward evaluation is a special case
            if (viaForward) {
                ++forward;
                CHECK(locateIn(document, name) == truth); // Part 1 agrees on consistent systems
            } else if (viaPropagation) {
                ++reverse;
            } else {
                ++simultaneous;
            }
            determinedWithFree += solution.statistics.freeVariables() > 0 ? 1 : 0;
            nonDyadic += (s.truth[i].first.d % 3 == 0 || s.truth[i].second.d % 3 == 0) ? 1 : 0;
        }

        // Instruction order and names do not matter.
        std::size_t target = generator() % s.names.size();
        while (!parsed.find(s.names[target])) {
            target = (target + 1) % s.names.size();
        }
        const day07::ConstraintSolution original = day07::solveConstraints(parsed, *parsed.find(s.names[target]));
        std::vector<std::string> reordered = s.lines;
        std::shuffle(reordered.begin(), reordered.end(), generator);
        std::string renamed = join(reordered, "\n");
        std::string prefix = "Q" + std::string(1, static_cast<char>('A' + sample % 26));
        renamed = std::regex_replace(renamed, std::regex("\\b([A-Z]+)\\b"), prefix + "$1");
        const day07::Document other = parseText(renamed);
        const day07::ConstraintSolution moved = day07::solveConstraints(other, *other.find(prefix + s.names[target]));
        CHECK(moved.target == original.target && moved.statistics.rank == original.statistics.rank &&
              moved.statistics.variables == original.statistics.variables);

        // A contradiction through a cycle is found by both solvers, whatever the target's status.
        // (Appending lines keeps every existing location id.)
        const std::string contradiction = document + "QQQQQQQ is +1,+0 from " + s.names[target] + "\n" +
                                          s.names[target] + " is +0,+0 from QQQQQQQ\n";
        CHECK_THROWS(std::invalid_argument,
                     day07::solveConstraints(parseText(contradiction), *parsed.find(s.names[target])));
        CHECK(!referenceSolve(contradiction, s.names[target]).consistent);
    }
    // Every category occurs.
    CHECK(forward > 0 && reverse > 0 && simultaneous > 0 && ambiguous > 0 && determinedWithFree > 0 && nonDyadic > 0);
    std::cout << "generated targets: " << forward << " forward, " << reverse << " single-unknown, " << simultaneous
              << " simultaneous, " << ambiguous << " ambiguous; " << determinedWithFree
              << " determined despite free variables, " << nonDyadic << " non-dyadic\n";
}

} // namespace

int main() {
    try {
        testDyadicLimits();
        testExample();
        testInstructions();
        testFractions();
        testDefinitionsAndCycles();
        testArithmeticBoundaries();
        testParsing();
        testGenerated();
        testCombine();
        testConstraintExample();
        testConstraintSystems();
        testConstraintArithmetic();
        testGeneratedSystems();
    } catch (const std::exception& error) {
        std::cerr << "FAILED: unexpected exception: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day07 tests passed\n";
    return EXIT_SUCCESS;
}
