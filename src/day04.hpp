#pragma once

#include <cstddef>
#include <cstdint>
#include <istream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace day04 {

inline constexpr char unknownColor = '?';

// A period p is valid when, within every residue class {i : i mod p == k}, all known colors agree.
// Wildcard compatibility is not transitive, so each known color is compared with the first known
// color of its class rather than only with its neighbor p positions away.
constexpr bool isValidPeriod(std::string_view barcode, std::size_t period) {
    for (std::size_t start = 0; start < period; ++start) {
        char classColor = unknownColor;
        for (std::size_t i = start; i < barcode.size(); i += period) {
            if (barcode[i] == unknownColor) {
                continue;
            }
            if (classColor == unknownColor) {
                classColor = barcode[i];
            } else if (barcode[i] != classColor) {
                return false;
            }
        }
    }
    return true;
}

// Minimum number of repeated printer instructions; 0 for an empty barcode.
// A period equal to the length is always valid, so only shorter periods need checking.
constexpr std::size_t minimumPeriod(std::string_view barcode) {
    for (std::size_t period = 1; period < barcode.size(); ++period) {
        if (isValidPeriod(barcode, period)) {
            return period;
        }
    }
    return barcode.size();
}

// All input lines stored back to back without separators.
struct Document {
    std::string barcode;                  // Part 2: the whole document as one barcode
    std::vector<std::size_t> lineLengths; // Part 1: each line is an independent barcode
};

// One barcode line per input line (characters from "roygbv?"); blank lines are skipped.
inline Document parseDocument(std::istream& input) {
    Document document;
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
        if (line.find_first_not_of("roygbv?") != std::string::npos) {
            throw std::invalid_argument("line " + std::to_string(lineNumber) +
                                        ": only the characters \"roygbv?\" are allowed");
        }
        document.barcode += line;
        document.lineLengths.push_back(line.size());
    }

    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    if (document.lineLengths.empty()) {
        throw std::invalid_argument("input contains no barcodes");
    }
    return document;
}

// Part 1: sum of the minimum periods of the individual lines.
inline std::uint64_t sumLineMinimumPeriods(const Document& document) {
    const std::string_view barcode = document.barcode;
    std::uint64_t total = 0;
    std::size_t offset = 0;
    for (const std::size_t length : document.lineLengths) {
        total += minimumPeriod(barcode.substr(offset, length));
        offset += length;
    }
    return total;
}

} // namespace day04
