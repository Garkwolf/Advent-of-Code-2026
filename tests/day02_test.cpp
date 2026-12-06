#include "day02.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <string_view>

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

using day02::totalDistance;

// Official examples, verified at compile time.
static_assert(totalDistance("obbvb") == 16);
static_assert(totalDistance("roygbv") == 11);
static_assert(totalDistance("vbgyor") == 30);
static_assert(totalDistance("vvvvvv") == 35);

constexpr std::string_view colors = "roygbv";

// Reference implementation: walk the infinite waypoint sequence one position at a time.
std::uint64_t simulateDistance(std::string_view program) {
    std::uint64_t position = 0;
    for (const char color : program) {
        do {
            ++position;
        } while (colors[position % colors.size()] != color);
    }
    return position;
}

void testSingleInstructions() {
    CHECK(totalDistance("") == 0);
    CHECK(totalDistance("r") == 6); // same as the starting color: a full cycle
    CHECK(totalDistance("o") == 1);
    CHECK(totalDistance("g") == 3);
    CHECK(totalDistance("v") == 5);
}

void testRepeatedColors() {
    CHECK(totalDistance("rrr") == 18);
    CHECK(totalDistance("gggg") == 3 + 3 * 6);
}

void testCycleBoundary() {
    CHECK(totalDistance("vr") == 5 + 1);
    CHECK(totalDistance("vo") == 5 + 2);
    CHECK(totalDistance("bo") == 4 + 3);
    CHECK(totalDistance("ygr") == 2 + 1 + 3);
}

void testAllTransitions() {
    // stepDistance[from][to], written out independently of the modular formula.
    constexpr std::array<std::array<std::uint64_t, 6>, 6> stepDistance = {{
        {6, 1, 2, 3, 4, 5},
        {5, 6, 1, 2, 3, 4},
        {4, 5, 6, 1, 2, 3},
        {3, 4, 5, 6, 1, 2},
        {2, 3, 4, 5, 6, 1},
        {1, 2, 3, 4, 5, 6},
    }};

    for (std::size_t from = 0; from < colors.size(); ++from) {
        for (std::size_t to = 0; to < colors.size(); ++to) {
            const std::string program{colors[from], colors[to]};
            const std::uint64_t expected = stepDistance[0][from] + stepDistance[from][to];
            CHECK(totalDistance(program) == expected);
            CHECK(simulateDistance(program) == expected);
        }
    }
}

void testAgainstSimulation() {
    std::mt19937 generator(2026); // fixed seed: deterministic programs
    for (const std::size_t length : {1, 2, 3, 7, 50, 1000, 100000}) {
        for (int sample = 0; sample < 20; ++sample) {
            std::string program(length, ' ');
            for (char& color : program) {
                color = colors[generator() % colors.size()];
            }
            CHECK(totalDistance(program) == simulateDistance(program));
        }
    }
}

void testInvalidColor() {
    CHECK_THROWS(std::invalid_argument, totalDistance("rx"));
    CHECK_THROWS(std::invalid_argument, totalDistance("R"));
    CHECK_THROWS(std::invalid_argument, totalDistance("ro\n"));
    CHECK_THROWS(std::invalid_argument, day02::rearrangedDistance("rx"));
}

// ---- Part 2 ----

using day02::rearrangedDistance;

static_assert(rearrangedDistance("rybryb") == 32);
static_assert(rearrangedDistance("vrvbvg") == 33);
static_assert(rearrangedDistance("groovyyoyo") == 55);
static_assert(rearrangedDistance("roygbvroygbvroygbv") == 103);

std::size_t stepsForward(std::size_t from, std::size_t to) {
    std::size_t steps = 0;
    do {
        ++steps;
    } while ((from + steps) % colors.size() != to);
    return steps;
}

struct GreedyResult {
    std::uint64_t distance = 0;
    std::string order;
};

// Reference: at every step, try each remaining color and take the one furthest ahead.
GreedyResult referenceGreedy(std::string_view program) {
    std::array<std::size_t, 6> remaining{};
    for (const char color : program) {
        ++remaining[colors.find(color)];
    }

    GreedyResult result;
    std::size_t current = 0;
    for (std::size_t step = 0; step < program.size(); ++step) {
        std::size_t best = 0;
        std::size_t bestSteps = 0;
        for (std::size_t candidate = 0; candidate < colors.size(); ++candidate) {
            if (remaining[candidate] != 0 && stepsForward(current, candidate) > bestSteps) {
                best = candidate;
                bestSteps = stepsForward(current, candidate);
            }
        }
        --remaining[best];
        result.distance += bestSteps;
        result.order += colors[best];
        current = best;
    }
    return result;
}

void testPart2Examples() {
    CHECK(referenceGreedy("rybryb").order == "rrbbyy");
    CHECK(referenceGreedy("vrvbvg").order == "rvvvbg");
    for (const std::string_view program : {"rybryb", "vrvbvg", "groovyyoyo", "roygbvroygbvroygbv"}) {
        CHECK(referenceGreedy(program).distance == rearrangedDistance(program));
    }
}

void testPart2Cases() {
    CHECK(rearrangedDistance("") == 0);

    // Single-color programs: one step from red.
    CHECK(rearrangedDistance("r") == 6);
    CHECK(rearrangedDistance("o") == 1);
    CHECK(rearrangedDistance("y") == 2);
    CHECK(rearrangedDistance("g") == 3);
    CHECK(rearrangedDistance("b") == 4);
    CHECK(rearrangedDistance("v") == 5);

    // Only one color, repeated.
    CHECK(rearrangedDistance("rrrr") == 24);
    CHECK(rearrangedDistance("oooo") == 1 + 3 * 6);
    CHECK(rearrangedDistance("vvv") == 5 + 2 * 6);

    // No red: the first step goes straight to the highest present color.
    CHECK(rearrangedDistance("ovygb") == 5 + 5 + 5 + 5 + 5); // v b g y o
    CHECK(rearrangedDistance("yyb") == 4 + 4 + 6);           // b y y

    // Missing intermediate colors.
    CHECK(rearrangedDistance("ovr") == 6 + 5 + 2); // r v o
    CHECK(rearrangedDistance("org") == 6 + 3 + 4); // r g o

    // Missing colors at the end of the reverse order (no y, no o).
    CHECK(rearrangedDistance("gbvr") == 6 + 5 + 5 + 5); // r v b g
    CHECK(rearrangedDistance("bbvv") == 5 + 6 + 5 + 6); // v v b b

    // All six colors.
    CHECK(rearrangedDistance("roygbv") == 6 + 5 * 5);
    CHECK(rearrangedDistance("vbgyor") == 6 + 5 * 5);
}

void testPart2PermutationIndependence() {
    std::string program = "groovyyoyo";
    std::ranges::sort(program);
    int permutations = 0;
    do {
        CHECK(rearrangedDistance(program) == 55);
        ++permutations;
    } while (std::ranges::next_permutation(program).found);
    CHECK(permutations == 25200); // 10! / (4! * 3!)
}

void testPart2AgainstReference() {
    // Every program up to length 7 (all color subsets, counts and orders).
    for (std::size_t length = 0; length <= 7; ++length) {
        std::size_t programCount = 1;
        for (std::size_t i = 0; i < length; ++i) {
            programCount *= colors.size();
        }
        std::string program(length, ' ');
        for (std::size_t code = 0; code < programCount; ++code) {
            for (std::size_t i = 0, digits = code; i < length; ++i, digits /= colors.size()) {
                program[i] = colors[digits % colors.size()];
            }
            const GreedyResult expected = referenceGreedy(program);
            CHECK(rearrangedDistance(program) == expected.distance);
            CHECK(totalDistance(expected.order) == expected.distance);
        }
    }

    std::mt19937 generator(2026); // fixed seed: deterministic programs
    for (const std::size_t length : {50, 1000, 20000}) {
        for (int sample = 0; sample < 10; ++sample) {
            std::string program(length, ' ');
            for (char& color : program) {
                color = colors[generator() % colors.size()];
            }
            CHECK(rearrangedDistance(program) == referenceGreedy(program).distance);
        }
    }
}

} // namespace

int main() {
    testSingleInstructions();
    testRepeatedColors();
    testCycleBoundary();
    testAllTransitions();
    testAgainstSimulation();
    testInvalidColor();
    testPart2Examples();
    testPart2Cases();
    testPart2PermutationIndependence();
    testPart2AgainstReference();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day02 tests passed\n";
    return EXIT_SUCCESS;
}
