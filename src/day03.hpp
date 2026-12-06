#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace day03 {

// Row-major cells: '#' is a tree, '.' is empty ground.
struct Grid {
    std::string cells;
    std::size_t width = 0;
};

inline Grid parseGrid(std::istream& input) {
    Grid grid;
    std::string line;
    std::size_t lineNumber = 0;
    bool blankLineSeen = false;

    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            blankLineSeen = true;
            continue;
        }

        const std::string location = "line " + std::to_string(lineNumber) + ": ";
        if (blankLineSeen) {
            throw std::invalid_argument(location + "blank line inside the grid");
        }
        if (grid.cells.empty()) {
            grid.width = line.size();
        } else if (line.size() != grid.width) {
            throw std::invalid_argument(location + "expected " + std::to_string(grid.width) + " cells, got " +
                                        std::to_string(line.size()));
        }
        if (line.find_first_not_of("#.") != std::string::npos) {
            throw std::invalid_argument(location + "only '#' and '.' are allowed");
        }
        grid.cells += line;
    }

    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    return grid;
}

// Counts axis-aligned squares with a tree on all four corners.
// Each square is enumerated once, by its top edge: a pair of trees (left < right) in one row
// fixes the side length, and only the two bottom corners remain to be checked.
constexpr std::uint64_t countTreeSquares(std::string_view cells, std::size_t width) {
    if (width == 0) {
        return 0;
    }
    const std::size_t height = cells.size() / width;
    const auto isTree = [cells, width](std::size_t x, std::size_t y) { return cells[y * width + x] == '#'; };

    std::uint64_t squares = 0;
    for (std::size_t top = 0; top + 1 < height; ++top) {
        const std::string_view row = cells.substr(top * width, width);
        const std::size_t maxSide = height - 1 - top;

        for (auto left = row.find('#'); left != std::string_view::npos; left = row.find('#', left + 1)) {
            for (auto right = row.find('#', left + 1); right != std::string_view::npos && right - left <= maxSide;
                 right = row.find('#', right + 1)) {
                const std::size_t bottom = top + (right - left);
                if (isTree(left, bottom) && isTree(right, bottom)) {
                    ++squares;
                }
            }
        }
    }
    return squares;
}

// Part 2: squares at any rotation, using exact integer vectors (x right, y down).
// A directed side v = Q - P generates the square P, Q, Q + rot(v), P + rot(v) with rot(a, b) = (-b, a).
// Traversed that way, a square's four sides are v and its three 90-degree rotations, and exactly one of
// those has dx > 0 and dy >= 0. Counting only that canonical direction counts every square once.
constexpr std::uint64_t countAllTreeSquares(std::string_view cells, std::size_t width) {
    if (width == 0) {
        return 0;
    }
    using Coordinate = std::ptrdiff_t;
    const auto gridWidth = static_cast<Coordinate>(width);
    const auto gridHeight = static_cast<Coordinate>(cells.size() / width);
    const auto isTree = [cells, gridWidth, gridHeight](Coordinate x, Coordinate y) {
        return x >= 0 && x < gridWidth && y >= 0 && y < gridHeight &&
               cells[static_cast<std::size_t>(y * gridWidth + x)] == '#';
    };

    struct Point {
        Coordinate x;
        Coordinate y;
    };
    std::vector<Point> trees; // row-major order
    trees.reserve(static_cast<std::size_t>(std::ranges::count(cells, '#')));
    for (auto index = cells.find('#'); index != std::string_view::npos; index = cells.find('#', index + 1)) {
        trees.push_back({static_cast<Coordinate>(index % width), static_cast<Coordinate>(index / width)});
    }

    std::uint64_t squares = 0;
    for (std::size_t i = 0; i < trees.size(); ++i) {
        const Point p = trees[i];
        // Later trees in row-major order have dy >= 0, and dx > 0 whenever dy == 0.
        for (std::size_t j = i + 1; j < trees.size(); ++j) {
            const Point q = trees[j];
            const Coordinate dx = q.x - p.x;
            const Coordinate dy = q.y - p.y;
            if (dy > p.x) {
                break; // the corner p + rot(v) has x = p.x - dy < 0 here and for all later trees
            }
            if (dx > 0 && isTree(p.x - dy, p.y + dx) && isTree(q.x - dy, q.y + dx)) {
                ++squares;
            }
        }
    }
    return squares;
}

} // namespace day03
