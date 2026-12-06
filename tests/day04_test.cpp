#include "day04.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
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

using day04::minimumPeriod;

// Official examples, verified at compile time.
static_assert(minimumPeriod("rgbrgbrgbr") == 3);
static_assert(minimumPeriod("?rv") == 2);
static_assert(minimumPeriod("o??v???y") == 5);
static_assert(minimumPeriod("??bg?v??") == 4);
static_assert(minimumPeriod("??b?????") == 1);
static_assert(minimumPeriod("???") == 1);
static_assert(minimumPeriod("rgbrgbrgbr") + minimumPeriod("?rv") + minimumPeriod("o??v???y") +
                  minimumPeriod("??bg?v??") + minimumPeriod("??b?????") + minimumPeriod("???") ==
              16);

// Reference 1: a period is invalid exactly when it divides the distance between two conflicting known colors.
std::size_t conflictDistanceReference(std::string_view barcode) {
    const std::size_t n = barcode.size();
    std::vector<bool> conflictAtDistance(n, false);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            if (barcode[i] != '?' && barcode[j] != '?' && barcode[i] != barcode[j]) {
                conflictAtDistance[j - i] = true;
            }
        }
    }
    for (std::size_t period = 1; period <= n; ++period) {
        bool valid = true;
        for (std::size_t distance = period; distance < n && valid; distance += period) {
            valid = !conflictAtDistance[distance];
        }
        if (valid) {
            return period;
        }
    }
    return 0; // empty barcode
}

// Smallest exact period of a fully known string (equality is transitive, so neighbors suffice).
std::size_t exactPeriod(std::string_view text) {
    for (std::size_t period = 1; period < text.size(); ++period) {
        bool valid = true;
        for (std::size_t i = 0; i + period < text.size() && valid; ++i) {
            valid = text[i] == text[i + period];
        }
        if (valid) {
            return period;
        }
    }
    return text.size();
}

// Reference 2: try every replacement of the wildcards and keep the best exact period.
std::size_t completionReference(std::string barcode, std::string_view alphabet, std::size_t from = 0) {
    const std::size_t next = barcode.find('?', from);
    if (next == std::string::npos) {
        return exactPeriod(barcode);
    }
    std::size_t best = barcode.size();
    for (const char color : alphabet) {
        barcode[next] = color;
        best = std::min(best, completionReference(barcode, alphabet, next + 1));
    }
    return best;
}

void testCases() {
    CHECK(minimumPeriod("") == 0);
    CHECK(minimumPeriod("r") == 1);
    CHECK(minimumPeriod("?") == 1);
    CHECK(minimumPeriod("????????") == 1);    // fully unknown
    CHECK(minimumPeriod("???r??") == 1);      // one known color
    CHECK(minimumPeriod("??r??r?r") == 1);
    CHECK(minimumPeriod("rrrr") == 1);        // repeated identical colors
    CHECK(minimumPeriod("roygbvroygbv") == 6); // fully known, periodic
    CHECK(minimumPeriod("roygbr") == 5);      // fully known, period 5 does not divide 6
    CHECK(minimumPeriod("rgbrg") == 3);       // period does not divide the length
    CHECK(minimumPeriod("roygbv") == 6);      // full length required

    // Conflicts separated by wildcards: neighbors are compatible, the residue class is not.
    CHECK(!day04::isValidPeriod("r?g", 1));
    CHECK(minimumPeriod("r?g") == 3);
    CHECK(minimumPeriod("r??g") == 2);
    CHECK(minimumPeriod("r???g") == 3);
    CHECK(minimumPeriod("r?????g") == 4);      // distance 6 rules out 1, 2, 3
    CHECK(minimumPeriod("rog") == 3);

    // Unknown positions at the beginning, middle and end.
    CHECK(minimumPeriod("?rgb") == 3);
    CHECK(minimumPeriod("rg?rg") == 3);
    CHECK(minimumPeriod("rgr?") == 2);

    // Longer than anything in the real input.
    std::string longPeriodic;
    for (int i = 0; i < 1000; ++i) {
        longPeriodic += "roygbvr"[i % 7];
    }
    CHECK(minimumPeriod(longPeriodic) == 7);
    longPeriodic[500] = '?';
    longPeriodic[3] = '?';
    CHECK(minimumPeriod(longPeriodic) == 7);
    CHECK(minimumPeriod("r" + std::string(999, 'g')) == 1000); // conflicts at every distance
    CHECK(minimumPeriod("r" + std::string(998, '?') + "g") == 2); // only distance 999 = 3^3 * 37 conflicts
}

void testExhaustive() {
    // Reduced alphabet with the wildcard: every barcode up to length 10 against the conflict reference.
    for (const auto& [alphabet, maxLength, useCompletion] :
         {std::tuple<std::string_view, std::size_t, bool>{"rg?", 10, false}, {"rgb?", 6, true}}) {
        for (std::size_t length = 0; length <= maxLength; ++length) {
            std::size_t count = 1;
            for (std::size_t i = 0; i < length; ++i) {
                count *= alphabet.size();
            }
            std::string barcode(length, ' ');
            for (std::size_t code = 0; code < count; ++code) {
                for (std::size_t i = 0, digits = code; i < length; ++i, digits /= alphabet.size()) {
                    barcode[i] = alphabet[digits % alphabet.size()];
                }
                const std::size_t period = minimumPeriod(barcode);
                CHECK(period == conflictDistanceReference(barcode));
                if (useCompletion && length > 0) {
                    CHECK(period == completionReference(barcode, alphabet.substr(0, alphabet.size() - 1)));
                }
            }
        }
    }
}

void testGeneratedWithInvariants() {
    constexpr std::string_view colors = "roygbv";
    std::mt19937 generator(2026); // fixed seed: deterministic barcodes
    for (const std::size_t length : {1, 2, 5, 8, 13, 40, 200}) {
        for (const unsigned unknownPercent : {0u, 30u, 70u, 95u}) {
            for (int sample = 0; sample < 50; ++sample) {
                // Mostly periodic barcodes, so that small periods actually occur.
                const std::size_t basePeriod = 1 + generator() % length;
                std::string barcode(length, ' ');
                for (std::size_t i = 0; i < length; ++i) {
                    const std::size_t source = generator() % 4 == 0 ? i : i % basePeriod;
                    barcode[i] = colors[(source * 2654435761u + sample) % colors.size()];
                    if (generator() % 100 < unknownPercent) {
                        barcode[i] = '?';
                    }
                }

                const std::size_t period = minimumPeriod(barcode);
                CHECK(period == conflictDistanceReference(barcode));
                CHECK(period >= 1 && period <= length);

                std::string reversed(barcode.rbegin(), barcode.rend());
                CHECK(minimumPeriod(reversed) == period);

                std::string renamed = barcode;
                for (char& color : renamed) {
                    if (color != '?') {
                        color = colors[(colors.find(color) + 1) % colors.size()];
                    }
                }
                CHECK(minimumPeriod(renamed) == period);

                std::string relaxed = barcode;
                relaxed[generator() % length] = '?';
                CHECK(minimumPeriod(relaxed) <= period);
            }
        }
    }
}

day04::Document parseText(const std::string& text) {
    std::istringstream stream(text);
    return day04::parseDocument(stream);
}

std::uint64_t sumOf(const std::string& text) {
    return day04::sumLineMinimumPeriods(parseText(text));
}

void testParsing() {
    CHECK(sumOf("rgbrgbrgbr\n?rv\no??v???y\n??bg?v??\n??b?????\n???\n") == 16);
    CHECK(sumOf("rgbrgbrgbr\r\n?rv\r\no??v???y\r\n??bg?v??\r\n??b?????\r\n???") == 16);
    CHECK(sumOf("r?g\n\nroygbv\n\n") == 3 + 6); // independent barcodes, blank lines skipped
    CHECK_THROWS(std::invalid_argument, sumOf("rgb\nrxb\n"));
    CHECK_THROWS(std::invalid_argument, sumOf("R\n"));
    CHECK_THROWS(std::invalid_argument, sumOf(""));
    CHECK_THROWS(std::invalid_argument, sumOf("\n\n"));
}

// ---- Part 2: the whole document is one barcode ----

std::size_t part2Of(const std::string& text) {
    return minimumPeriod(parseText(text).barcode);
}

// True when repeating `instructions` reproduces every known color of `barcode`.
bool reproduces(std::string_view barcode, std::string_view instructions) {
    for (std::size_t i = 0; i < barcode.size(); ++i) {
        if (barcode[i] != '?' && barcode[i] != instructions[i % instructions.size()]) {
            return false;
        }
    }
    return true;
}

// Splits a barcode into lines of random length 1..maxLine.
std::string splitIntoLines(std::string_view barcode, std::mt19937& generator, std::size_t maxLine,
                           std::string_view lineEnd) {
    std::string text;
    for (std::size_t offset = 0; offset < barcode.size();) {
        const std::size_t length = std::min<std::size_t>(1 + generator() % maxLine, barcode.size() - offset);
        text.append(barcode.substr(offset, length)).append(lineEnd);
        offset += length;
    }
    return text;
}

// Repeats `pattern` up to `length` characters, then hides `unknownPercent` of the positions from `firstHidden` on.
std::string periodicBarcode(std::string_view pattern, std::size_t length, unsigned unknownPercent,
                            std::size_t firstHidden, std::mt19937& generator) {
    std::string barcode(length, ' ');
    for (std::size_t i = 0; i < length; ++i) {
        barcode[i] = i >= firstHidden && generator() % 100 < unknownPercent ? '?' : pattern[i % pattern.size()];
    }
    return barcode;
}

void testPart2Example() {
    const std::string document = "rro??\n?g\n?g???\n??r?????\n??g?\n??\nyy?v?o\n???v\nb?g??\n?y??v?or\n????r?o\n??\n"
                                 "?????\n?r??v?r\n";
    const day04::Document parsed = parseText(document);
    CHECK(parsed.barcode == "rro???g?g?????r???????g???yy?v?o???vb?g???y??v?or????r?o????????r??v?r");
    CHECK(parsed.lineLengths.size() == 14);
    CHECK(minimumPeriod(parsed.barcode) == 16);
    CHECK(conflictDistanceReference(parsed.barcode) == 16);
    CHECK(reproduces(parsed.barcode, "rrovbrgogryybvro"));
}

void testPart2LineBoundaries() {
    CHECK(part2Of("o??v???y\n") == 5); // single line: same as Part 1
    CHECK(sumOf("rr\ngg\n") == 1 + 1);
    CHECK(part2Of("rr\ngg\n") == 4); // "rrgg": the conflicts span the former line boundary
    CHECK(part2Of("r\n?\ng") == 3);  // "r?g"

    std::mt19937 generator(4);
    const std::string barcode = periodicBarcode("rygbvoorg", 5000, 60, 0, generator);
    const std::size_t expected = minimumPeriod(barcode);
    for (const std::string_view lineEnd : {"\n", "\r\n"}) {
        for (const std::size_t maxLine : {1, 2, 7, 80, 5000}) {
            const day04::Document document = parseText(splitIntoLines(barcode, generator, maxLine, lineEnd));
            CHECK(document.barcode == barcode);
            CHECK(minimumPeriod(document.barcode) == expected);
        }
    }
}

void testPart2LongBarcodes() {
    constexpr std::size_t length = 100'000;
    std::mt19937 generator(9);

    CHECK(minimumPeriod(std::string(length, '?')) == 1);

    std::string oneColor(length, '?');
    for (std::size_t i = 0; i < length; i += 37) {
        oneColor[i] = 'v';
    }
    CHECK(minimumPeriod(oneColor) == 1);

    // "roygbvrrg" is primitive, and the first two copies stay fully known, so any period p < 9 would
    // (by Fine and Wilf) give that prefix the period gcd(p, 9), contradicting primitivity: the answer is 9.
    // 9 does not divide 100000.
    const std::string_view pattern = "roygbvrrg";
    CHECK(minimumPeriod(periodicBarcode(pattern, length, 0, 0, generator)) == 9);
    CHECK(minimumPeriod(periodicBarcode(pattern, length, 90, 2 * pattern.size(), generator)) == 9);

    // Conflict at the very end of an otherwise periodic barcode.
    std::string endConflict = periodicBarcode(pattern, 3000, 50, 2 * pattern.size(), generator);
    endConflict.back() = endConflict[endConflict.size() - 1 - pattern.size()] == 'r' ? 'g' : 'r';
    endConflict[endConflict.size() - 1 - pattern.size()] = endConflict.back() == 'r' ? 'g' : 'r';
    const std::size_t endPeriod = minimumPeriod(endConflict);
    CHECK(endPeriod > pattern.size());
    CHECK(endPeriod == conflictDistanceReference(endConflict));

    // Full length required: "rgg...g" conflicts at every distance.
    CHECK(minimumPeriod("r" + std::string(length - 1, 'g')) == length);

    // Validity is not monotonic in the period, so every smaller period must be checked.
    CHECK(!day04::isValidPeriod("r??g", 1));
    CHECK(day04::isValidPeriod("r??g", 2));
    CHECK(!day04::isValidPeriod("r??g", 3));
    CHECK(day04::isValidPeriod("r??g", 4));
    CHECK(minimumPeriod("r???????g") == 3); // distance 8 rules out 1, 2, 4 and 8
}

void testPart2ConstructedPeriods() {
    constexpr std::string_view colors = "roygbv";
    std::mt19937 generator(2026); // fixed seed: deterministic barcodes
    for (int sample = 0; sample < 60; ++sample) {
        const std::size_t patternLength = 1 + generator() % 150;
        std::string pattern(patternLength, ' ');
        for (char& color : pattern) {
            color = colors[generator() % colors.size()];
        }
        const std::size_t length = patternLength + generator() % 2000;
        const unsigned unknownPercent = generator() % 100;
        const std::string barcode = periodicBarcode(pattern, length, unknownPercent, 0, generator);

        // The generating period is valid but not necessarily minimal; minimality is checked independently.
        const std::size_t period = minimumPeriod(barcode);
        CHECK(day04::isValidPeriod(barcode, patternLength));
        CHECK(period <= patternLength);
        CHECK(period == conflictDistanceReference(barcode));
    }
}

} // namespace

int main() {
    testCases();
    testExhaustive();
    testGeneratedWithInvariants();
    testParsing();
    testPart2Example();
    testPart2LineBoundaries();
    testPart2LongBarcodes();
    testPart2ConstructedPeriods();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day04 tests passed\n";
    return EXIT_SUCCESS;
}
