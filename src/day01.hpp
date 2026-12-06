#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace day01 {

using Id = std::int64_t;

struct IdFrequency {
    Id id;
    std::size_t count;
};

class InsufficientIdsError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// The third and fourth most frequent IDs share a count, so "the three most frequent" is not unique.
class AmbiguousTieError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline std::string_view trim(std::string_view text) {
    constexpr std::string_view whitespace = " \t\r\n";
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
}

// One integer ID per line. Blank lines are skipped; any other non-integer line is an error.
inline std::vector<Id> parseIds(std::istream& input) {
    std::vector<Id> ids;
    std::string line;
    std::size_t lineNumber = 0;

    while (std::getline(input, line)) {
        ++lineNumber;
        const std::string_view text = trim(line);
        if (text.empty()) {
            continue;
        }

        Id id{};
        const char* const end = text.data() + text.size();
        const auto [parsedEnd, error] = std::from_chars(text.data(), end, id);
        if (error != std::errc{} || parsedEnd != end) {
            throw std::invalid_argument("line " + std::to_string(lineNumber) +
                                        ": expected an integer ID, got '" + std::string(text) + "'");
        }
        ids.push_back(id);
    }

    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    return ids;
}

enum class FrequencyOrder { MostFrequentFirst, LeastFrequentFirst };

// One entry per distinct ID, in unspecified order.
inline std::vector<IdFrequency> countFrequencies(std::span<const Id> ids) {
    std::unordered_map<Id, std::size_t> counts;
    for (const Id id : ids) {
        ++counts[id];
    }

    std::vector<IdFrequency> frequencies;
    frequencies.reserve(counts.size());
    for (const auto& [id, count] : counts) {
        frequencies.push_back({id, count});
    }
    return frequencies;
}

// Returns the first three IDs in the given frequency order (ties broken by ascending ID).
// Reorders `frequencies`; the table remains valid for further selections.
inline std::array<IdFrequency, 3> selectThreeIds(std::span<IdFrequency> frequencies, FrequencyOrder order) {
    if (frequencies.size() < 3) {
        throw InsufficientIdsError("need at least 3 distinct IDs, found " + std::to_string(frequencies.size()));
    }

    const bool mostFrequentFirst = order == FrequencyOrder::MostFrequentFirst;
    const auto ranksBefore = [mostFrequentFirst](const IdFrequency& lhs, const IdFrequency& rhs) {
        if (lhs.count != rhs.count) {
            return mostFrequentFirst ? lhs.count > rhs.count : lhs.count < rhs.count;
        }
        return lhs.id < rhs.id;
    };

    // Rank one extra entry so a tie across the selection boundary can be detected.
    const std::size_t rankedCount = std::min<std::size_t>(frequencies.size(), 4);
    std::partial_sort(frequencies.begin(), frequencies.begin() + static_cast<std::ptrdiff_t>(rankedCount),
                      frequencies.end(), ranksBefore);

    if (rankedCount == 4 && frequencies[2].count == frequencies[3].count) {
        throw AmbiguousTieError("IDs " + std::to_string(frequencies[2].id) + " and " +
                                std::to_string(frequencies[3].id) + " tie for third " +
                                (mostFrequentFirst ? "most" : "least") + " frequent with " +
                                std::to_string(frequencies[2].count) + " occurrences");
    }

    return {frequencies[0], frequencies[1], frequencies[2]};
}

inline Id checkedMultiply(Id lhs, Id rhs) {
    constexpr Id max = std::numeric_limits<Id>::max();
    constexpr Id min = std::numeric_limits<Id>::min();
    const bool overflows = lhs > 0 ? (rhs > 0 ? lhs > max / rhs : rhs < min / lhs)
                                   : (rhs > 0 ? lhs < min / rhs : lhs != 0 && rhs < max / lhs);
    if (overflows) {
        throw std::overflow_error("product of IDs overflows a 64-bit integer");
    }
    return lhs * rhs;
}

inline Id productOfIds(const std::array<IdFrequency, 3>& selected) {
    return checkedMultiply(checkedMultiply(selected[0].id, selected[1].id), selected[2].id);
}

inline Id solvePart1(std::span<IdFrequency> frequencies) {
    return productOfIds(selectThreeIds(frequencies, FrequencyOrder::MostFrequentFirst));
}

inline Id solvePart2(std::span<IdFrequency> frequencies) {
    return productOfIds(selectThreeIds(frequencies, FrequencyOrder::LeastFrequentFirst));
}

} // namespace day01
