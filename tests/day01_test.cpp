#include "day01.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>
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

using day01::Id;

const std::vector<Id> exampleIds = {57, 57, 55, 57, 76, 78, 57, 45, 43, 78, 43,
                                    76, 43, 78, 57, 45, 57, 76, 43, 43, 76};

std::vector<Id> parse(const std::string& text) {
    std::istringstream stream(text);
    return day01::parseIds(stream);
}

std::array<day01::IdFrequency, 3> select(const std::vector<Id>& ids, day01::FrequencyOrder order) {
    std::vector<day01::IdFrequency> frequencies = day01::countFrequencies(ids);
    return day01::selectThreeIds(frequencies, order);
}

std::array<day01::IdFrequency, 3> mostFrequent(const std::vector<Id>& ids) {
    return select(ids, day01::FrequencyOrder::MostFrequentFirst);
}

std::array<day01::IdFrequency, 3> leastFrequent(const std::vector<Id>& ids) {
    return select(ids, day01::FrequencyOrder::LeastFrequentFirst);
}

Id part1(const std::vector<Id>& ids) {
    std::vector<day01::IdFrequency> frequencies = day01::countFrequencies(ids);
    return day01::solvePart1(frequencies);
}

Id part2(const std::vector<Id>& ids) {
    std::vector<day01::IdFrequency> frequencies = day01::countFrequencies(ids);
    return day01::solvePart2(frequencies);
}

void testExample() {
    CHECK(part1(exampleIds) == 186276);

    const auto top = mostFrequent(exampleIds);
    CHECK(top[0].id == 57 && top[0].count == 6);
    CHECK(top[1].id == 43 && top[1].count == 5);
    CHECK(top[2].id == 76 && top[2].count == 4);

    const auto bottom = leastFrequent(exampleIds);
    CHECK(bottom[0].id == 55 && bottom[0].count == 1);
    CHECK(bottom[1].id == 45 && bottom[1].count == 2);
    CHECK(bottom[2].id == 78 && bottom[2].count == 3);
    CHECK(part2(exampleIds) == 193050);

    // Both parts share one frequency table; selection reorders it without invalidating it.
    std::vector<day01::IdFrequency> frequencies = day01::countFrequencies(exampleIds);
    CHECK(frequencies.size() == 6);
    CHECK(day01::solvePart1(frequencies) == 186276);
    CHECK(day01::solvePart2(frequencies) == 193050);
    CHECK(day01::solvePart1(frequencies) == 186276);
}

void testExactlyThreeDistinct() {
    const std::vector<Id> ids = {5, 9, 7, 9, 5, 9};
    const auto top = mostFrequent(ids);
    CHECK(top[0].id == 9 && top[0].count == 3);
    CHECK(top[1].id == 5 && top[1].count == 2);
    CHECK(top[2].id == 7 && top[2].count == 1);
    CHECK(part1(ids) == 315);

    const auto bottom = leastFrequent(ids);
    CHECK(bottom[0].id == 7 && bottom[0].count == 1);
    CHECK(bottom[1].id == 5 && bottom[1].count == 2);
    CHECK(bottom[2].id == 9 && bottom[2].count == 3);
    CHECK(part2(ids) == 315);
}

void testTiesWithinSelection() {
    // Ties among the selected three do not change the selected set.
    CHECK(part1(std::vector<Id>{1, 1, 2, 2, 3, 3}) == 6);
    CHECK(part2(std::vector<Id>{1, 1, 2, 2, 3, 3}) == 6);
    CHECK(part1(std::vector<Id>{1, 1, 2, 2, 3, 3, 4}) == 6);
    CHECK(part2(std::vector<Id>{1, 2, 3, 4, 4, 5, 5, 5}) == 6);
}

void testMoreThanThreeDistinct() {
    const std::vector<Id> ids = {1, 2, 2, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 5};
    CHECK(part1(ids) == 5 * 4 * 3);
    CHECK(part2(ids) == 1 * 2 * 3);
}

void testOrderIndependence() {
    std::vector<Id> ids = exampleIds;
    std::ranges::reverse(ids);
    CHECK(part1(ids) == 186276);
    CHECK(part2(ids) == 193050);

    std::ranges::sort(ids);
    CHECK(part1(ids) == 186276);
    CHECK(part2(ids) == 193050);

    std::ranges::rotate(ids, ids.begin() + 7);
    CHECK(part1(ids) == 186276);
    CHECK(part2(ids) == 193050);
}

void testRepeatedOccurrences() {
    std::vector<Id> ids(1000, 10);
    ids.insert(ids.end(), 500, 20);
    ids.insert(ids.end(), 2, 30);
    ids.push_back(40);

    const auto top = mostFrequent(ids);
    CHECK(top[0].id == 10 && top[0].count == 1000);
    CHECK(top[1].id == 20 && top[1].count == 500);
    CHECK(top[2].id == 30 && top[2].count == 2);
    CHECK(part1(ids) == 6000);

    const auto bottom = leastFrequent(ids);
    CHECK(bottom[0].id == 40 && bottom[0].count == 1);
    CHECK(bottom[1].id == 30 && bottom[1].count == 2);
    CHECK(bottom[2].id == 20 && bottom[2].count == 500);
    CHECK(part2(ids) == 24000);
}

void testInsufficientInput() {
    CHECK(parse("").empty());
    CHECK_THROWS(day01::InsufficientIdsError, part1(std::vector<Id>{}));
    CHECK_THROWS(day01::InsufficientIdsError, part1(std::vector<Id>{7}));
    CHECK_THROWS(day01::InsufficientIdsError, part1(std::vector<Id>{7, 7, 8, 8, 8}));
    CHECK_THROWS(day01::InsufficientIdsError, part2(std::vector<Id>{}));
    CHECK_THROWS(day01::InsufficientIdsError, part2(std::vector<Id>{7, 7, 8, 8, 8}));
}

void testAmbiguousTie() {
    CHECK_THROWS(day01::AmbiguousTieError, part1(std::vector<Id>{1, 1, 2, 2, 3, 4}));
    CHECK_THROWS(day01::AmbiguousTieError, part1(std::vector<Id>{1, 2, 3, 4}));
    CHECK_THROWS(day01::AmbiguousTieError, part1(std::vector<Id>{9, 9, 9, 1, 1, 2, 2, 3, 3}));
    CHECK_THROWS(day01::AmbiguousTieError, part2(std::vector<Id>{1, 1, 2, 2, 3, 4}));
    CHECK_THROWS(day01::AmbiguousTieError, part2(std::vector<Id>{1, 2, 3, 4}));

    // Counts 1:1, 2:2, 3:2, 4:2, 5:4, 6:5, 7:6 -> only the least-frequent boundary is tied.
    const std::vector<Id> lowTie = {1, 2, 2, 3, 3, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7};
    CHECK(part1(lowTie) == 7 * 6 * 5);
    CHECK_THROWS(day01::AmbiguousTieError, part2(lowTie));

    // Counts 10:9, 20:8, 30:5, 40:5, 1:1, 2:2, 3:3 -> only the most-frequent boundary is tied.
    std::vector<Id> highTie = {1, 2, 2, 3, 3, 3};
    highTie.insert(highTie.end(), 9, 10);
    highTie.insert(highTie.end(), 8, 20);
    highTie.insert(highTie.end(), 5, 30);
    highTie.insert(highTie.end(), 5, 40);
    CHECK_THROWS(day01::AmbiguousTieError, part1(highTie));
    CHECK(part2(highTie) == 6);
}

void testParsing() {
    CHECK((parse("57\r\n 43 \n\n76\n") == std::vector<Id>{57, 43, 76}));
    CHECK((parse("-5\n0\n12") == std::vector<Id>{-5, 0, 12}));
    CHECK_THROWS(std::invalid_argument, parse("12\nabc\n"));
    CHECK_THROWS(std::invalid_argument, parse("12 13\n"));
    CHECK_THROWS(std::invalid_argument, parse("1.5\n"));
    CHECK_THROWS(std::invalid_argument, parse("99999999999999999999\n"));
}

void testOverflow() {
    constexpr Id large = std::numeric_limits<Id>::max() / 2;
    CHECK_THROWS(std::overflow_error, part1(std::vector<Id>{large, large, large, 3, 3, 4}));
    CHECK(day01::checkedMultiply(-3, 4) == -12);
    CHECK(day01::checkedMultiply(std::numeric_limits<Id>::min(), 1) == std::numeric_limits<Id>::min());
    CHECK_THROWS(std::overflow_error, day01::checkedMultiply(std::numeric_limits<Id>::min(), -1));
}

} // namespace

int main() {
    testExample();
    testExactlyThreeDistinct();
    testTiesWithinSelection();
    testMoreThanThreeDistinct();
    testOrderIndependence();
    testRepeatedOccurrences();
    testInsufficientInput();
    testAmbiguousTie();
    testParsing();
    testOverflow();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day01 tests passed\n";
    return EXIT_SUCCESS;
}
