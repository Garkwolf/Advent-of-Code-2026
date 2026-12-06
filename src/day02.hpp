#pragma once

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace day02 {

// Waypoint colors in cycle order; the robot starts on a red waypoint (index 0).
inline constexpr std::string_view colorCycle = "roygbv";
inline constexpr int cycleLength = static_cast<int>(colorCycle.size());

constexpr int colorIndex(char color) {
    const auto index = colorCycle.find(color);
    if (index == std::string_view::npos) {
        throw std::invalid_argument(std::string("invalid color '") + color + "'");
    }
    return static_cast<int>(index);
}

// Each instruction moves strictly forward to the next waypoint of the target color,
// i.e. ((target - current - 1) mod 6) + 1 positions: 1..5 for another color, 6 for the same one.
constexpr std::uint64_t totalDistance(std::string_view program) {
    std::uint64_t distance = 0;
    int current = 0;
    for (const char color : program) {
        const int target = colorIndex(color);
        distance += static_cast<std::uint64_t>((target - current + cycleLength - 1) % cycleLength + 1);
        current = target;
    }
    return distance;
}

// Part 2: instructions are reordered by always taking the one that moves the robot furthest.
// That order is all reds first, then the remaining colors grouped in reverse cycle order (v, b, g, y, o).
// Each step passes red again (+6 relative to the color index) except the single first step onto a
// non-red color, so the robot ends at absolute position 6 * N - (6 - m), where m is the smallest
// non-red color index present, or 6 when no non-red color is present.
constexpr std::uint64_t rearrangedDistance(std::string_view program) {
    int lastColor = cycleLength;
    for (const char color : program) {
        if (const int index = colorIndex(color); index != 0) {
            lastColor = std::min(lastColor, index);
        }
    }
    constexpr auto lap = static_cast<std::uint64_t>(cycleLength);
    return lap * program.size() - static_cast<std::uint64_t>(cycleLength - lastColor);
}

} // namespace day02
