#include "day03.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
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

using day03::countTreeSquares;

// Official examples (rows concatenated), verified at compile time.
static_assert(countTreeSquares("#...#"
                               "....."
                               "....."
                               "....."
                               "#...#",
                               5) == 1);
static_assert(countTreeSquares("#.###"
                               ".##.#"
                               "##.##"
                               ".#.#."
                               ".##.#",
                               5) == 1);
static_assert(countTreeSquares("#..#"
                               ".##."
                               ".##."
                               "#..#",
                               4) == 2);
static_assert(countTreeSquares("#...#"
                               "....."
                               "..#.#"
                               "....."
                               "#.#.#",
                               5) == 2);
static_assert(countTreeSquares("#.#.#"
                               "....."
                               "#.#.#"
                               "....."
                               "#.#.#",
                               5) == 5);
static_assert(countTreeSquares("#####"
                               "#####"
                               "#####"
                               "#####"
                               "#####",
                               5) == 30);

// Reference: try every top-left corner and every side length that fits.
std::uint64_t referenceCount(std::string_view cells, std::size_t width) {
    if (width == 0) {
        return 0;
    }
    const std::size_t height = cells.size() / width;
    const auto isTree = [&](std::size_t x, std::size_t y) { return cells[y * width + x] == '#'; };

    std::uint64_t squares = 0;
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            for (std::size_t d = 1; x + d < width && y + d < height; ++d) {
                if (isTree(x, y) && isTree(x + d, y) && isTree(x, y + d) && isTree(x + d, y + d)) {
                    ++squares;
                }
            }
        }
    }
    return squares;
}

std::string randomCells(std::mt19937& generator, std::size_t width, std::size_t height, unsigned treePercent) {
    std::string cells(width * height, '.');
    for (char& cell : cells) {
        if (generator() % 100 < treePercent) {
            cell = '#';
        }
    }
    return cells;
}

void testDegenerateGrids() {
    CHECK(countTreeSquares("", 0) == 0);
    CHECK(countTreeSquares("#", 1) == 0);         // single tree
    CHECK(countTreeSquares("#####", 5) == 0);     // single row
    CHECK(countTreeSquares("#####", 1) == 0);     // single column
    CHECK(countTreeSquares("........", 4) == 0);  // no trees
    CHECK(countTreeSquares("####", 2) == 1);      // full 2x2
}

void testFullGrids() {
    for (std::size_t n = 1; n <= 60; ++n) {
        std::uint64_t expected = 0;
        for (std::size_t d = 1; d < n; ++d) {
            expected += (n - d) * (n - d);
        }
        CHECK(countTreeSquares(std::string(n * n, '#'), n) == expected);
    }

    // Full rectangular grids: sum of (W - d)(H - d) over the side lengths that fit.
    for (const auto [width, height] : {std::pair<std::size_t, std::size_t>{5, 2}, {2, 5}, {7, 3}, {3, 11}, {64, 65}}) {
        std::uint64_t expected = 0;
        for (std::size_t d = 1; d < width && d < height; ++d) {
            expected += (width - d) * (height - d);
        }
        CHECK(countTreeSquares(std::string(width * height, '#'), width) == expected);
    }
}

void testShapes() {
    // Non-square rectangles.
    CHECK(countTreeSquares("#..#"
                           "#..#",
                           4) == 0);
    CHECK(countTreeSquares("#.#"
                           "..."
                           "..."
                           "#.#",
                           3) == 0);

    // Rotated squares.
    CHECK(countTreeSquares(".#."
                           "#.#"
                           ".#.",
                           3) == 0);
    CHECK(countTreeSquares("..#.."
                           "....."
                           "#...#"
                           "....."
                           "..#..",
                           5) == 0);

    // Extra trees along the edges and inside do not invalidate a square.
    CHECK(countTreeSquares("###"
                           "#.#"
                           "###",
                           3) == 1);
    CHECK(countTreeSquares("#.#"
                           ".#."
                           "#.#",
                           3) == 1);

    // Overlapping and nested squares: full 4x4 = 9 + 4 + 1.
    CHECK(countTreeSquares("################", 4) == 14);

    // Squares touching the right and bottom boundaries.
    CHECK(countTreeSquares("..."
                           ".##"
                           ".##",
                           3) == 1);
    CHECK(countTreeSquares("....#.#"
                           "......."
                           "....#.#",
                           7) == 1);
}

void testAllFourByFourGrids() {
    std::string cells(16, '.');
    for (unsigned mask = 0; mask < (1u << 16); ++mask) {
        for (std::size_t i = 0; i < cells.size(); ++i) {
            cells[i] = (mask >> i) & 1u ? '#' : '.';
        }
        CHECK(countTreeSquares(cells, 4) == referenceCount(cells, 4));
    }
}

void testGeneratedGrids() {
    std::mt19937 generator(2026); // fixed seed: deterministic grids
    const std::pair<std::size_t, std::size_t> sizes[] = {
        {1, 40}, {40, 1}, {2, 9}, {9, 2}, {17, 33}, {33, 17}, {63, 63}, {64, 64}, {65, 65}, {127, 130}, {141, 141},
    };
    for (const auto [width, height] : sizes) {
        for (const unsigned treePercent : {0u, 3u, 10u, 30u, 70u, 95u, 100u}) {
            const std::string cells = randomCells(generator, width, height, treePercent);
            CHECK(countTreeSquares(cells, width) == referenceCount(cells, width));
        }
    }
}

day03::Grid parse(const std::string& text) {
    std::istringstream stream(text);
    return day03::parseGrid(stream);
}

void testParsing() {
    const day03::Grid grid = parse("#.#\r\n...\r\n#.#\r\n");
    CHECK(grid.width == 3);
    CHECK(grid.cells == "#.#...#.#");

    CHECK(parse("##\n##").cells == "####");
    CHECK(parse("#.\n.#\n\n\n").cells == "#..#"); // trailing blank lines
    CHECK(parse("").cells.empty());

    CHECK_THROWS(std::invalid_argument, parse("##\n#\n"));       // ragged rows
    CHECK_THROWS(std::invalid_argument, parse("#x\n##\n"));      // invalid character
    CHECK_THROWS(std::invalid_argument, parse("##\n\n##\n"));    // blank line inside the grid
}

// ---- Part 2 ----

using day03::countAllTreeSquares;

static_assert(countAllTreeSquares("#...#"
                                  "....."
                                  "....."
                                  "....."
                                  "#...#",
                                  5) == 1);
static_assert(countAllTreeSquares(".#..."
                                  "....#"
                                  "....."
                                  "#...."
                                  "...#.",
                                  5) == 1);
static_assert(countAllTreeSquares("..#.."
                                  "....."
                                  "#...#"
                                  "....."
                                  "..#..",
                                  5) == 1);
static_assert(countAllTreeSquares("....#.."
                                  "......."
                                  "#......"
                                  "......."
                                  "......#"
                                  "......."
                                  "..#....",
                                  7) == 1);
static_assert(countAllTreeSquares("#..#..#"
                                  "......."
                                  "......."
                                  "#..#..#"
                                  "......."
                                  "......."
                                  "#..#..#",
                                  7) == 6);
static_assert(countAllTreeSquares("..#...."
                                  "....#.."
                                  ".#....#"
                                  "...#..."
                                  "#....#."
                                  "..#...."
                                  "....#..",
                                  7) == 6);
static_assert(countAllTreeSquares("#.###"
                                  ".##.#"
                                  "##.##"
                                  ".#.#."
                                  ".##.#",
                                  5) == 5);

struct Point {
    long long x;
    long long y;
};

std::vector<Point> treePoints(std::string_view cells, std::size_t width) {
    std::vector<Point> points;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (cells[i] == '#') {
            points.push_back({static_cast<long long>(i % width), static_cast<long long>(i / width)});
        }
    }
    return points;
}

// Reference: every pair of trees as a diagonal. In doubled coordinates the other two vertices are
// (P + C) +/- rot(C - P); they are lattice points only when dx + dy is even. Each square has two diagonals.
std::uint64_t referenceDiagonalCount(std::string_view cells, std::size_t width) {
    if (width == 0) {
        return 0;
    }
    const auto w = static_cast<long long>(width);
    const auto h = static_cast<long long>(cells.size() / width);
    const auto isTree = [&](long long x, long long y) {
        return x >= 0 && x < w && y >= 0 && y < h && cells[static_cast<std::size_t>(y * w + x)] == '#';
    };

    const std::vector<Point> trees = treePoints(cells, width);
    std::uint64_t diagonals = 0;
    for (std::size_t i = 0; i < trees.size(); ++i) {
        for (std::size_t j = i + 1; j < trees.size(); ++j) {
            const Point a = trees[i];
            const Point c = trees[j];
            const long long dx = c.x - a.x;
            const long long dy = c.y - a.y;
            if ((dx + dy) % 2 != 0) {
                continue; // the other two vertices would not be lattice points
            }
            const long long sumX = a.x + c.x;
            const long long sumY = a.y + c.y;
            if (isTree((sumX - dy) / 2, (sumY + dx) / 2) && isTree((sumX + dy) / 2, (sumY - dx) / 2)) {
                ++diagonals;
            }
        }
    }
    return diagonals / 2;
}

long long squaredDistance(Point a, Point b) {
    return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
}

// Brute force over every 4-subset of trees: four equal sides s > 0 and two equal diagonals 2s.
std::uint64_t referenceSubsetCount(std::string_view cells, std::size_t width) {
    const std::vector<Point> trees = width == 0 ? std::vector<Point>{} : treePoints(cells, width);
    const std::size_t n = trees.size();
    std::uint64_t squares = 0;
    for (std::size_t a = 0; a < n; ++a) {
        for (std::size_t b = a + 1; b < n; ++b) {
            for (std::size_t c = b + 1; c < n; ++c) {
                for (std::size_t d = c + 1; d < n; ++d) {
                    const Point p = trees[a], q = trees[b], r = trees[c], s = trees[d];
                    std::array<long long, 6> distances = {squaredDistance(p, q), squaredDistance(p, r),
                                                          squaredDistance(p, s), squaredDistance(q, r),
                                                          squaredDistance(q, s), squaredDistance(r, s)};
                    std::ranges::sort(distances);
                    if (distances[0] > 0 && distances[0] == distances[3] && distances[4] == distances[5] &&
                        distances[4] == 2 * distances[0]) {
                        ++squares;
                    }
                }
            }
        }
    }
    return squares;
}

// Map transformations (row-major cells, given width and height).
std::string reflectLeftRight(std::string_view cells, std::size_t width, std::size_t height) {
    std::string result(cells.size(), '.');
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            result[y * width + (width - 1 - x)] = cells[y * width + x];
        }
    }
    return result;
}

std::string reflectTopBottom(std::string_view cells, std::size_t width, std::size_t height) {
    std::string result(cells.size(), '.');
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            result[(height - 1 - y) * width + x] = cells[y * width + x];
        }
    }
    return result;
}

// Result has width `height`.
std::string transpose(std::string_view cells, std::size_t width, std::size_t height) {
    std::string result(cells.size(), '.');
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            result[x * height + y] = cells[y * width + x];
        }
    }
    return result;
}

// Clockwise by 90 degrees; result has width `height`.
std::string rotateClockwise(std::string_view cells, std::size_t width, std::size_t height) {
    std::string result(cells.size(), '.');
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            result[x * height + (height - 1 - y)] = cells[y * width + x];
        }
    }
    return result;
}

void checkInvariants(const std::string& cells, std::size_t width, std::size_t height, std::uint64_t expected) {
    CHECK(countAllTreeSquares(reflectLeftRight(cells, width, height), width) == expected);
    CHECK(countAllTreeSquares(reflectTopBottom(cells, width, height), width) == expected);
    CHECK(countAllTreeSquares(transpose(cells, width, height), height) == expected);
    CHECK(countAllTreeSquares(rotateClockwise(cells, width, height), height) == expected);
    CHECK(countAllTreeSquares(cells, width) >= countTreeSquares(cells, width));
}

void testPart2Cases() {
    // Degenerate grids and fewer than four trees.
    CHECK(countAllTreeSquares("", 0) == 0);
    CHECK(countAllTreeSquares("#####", 5) == 0);
    CHECK(countAllTreeSquares("#####", 1) == 0);
    CHECK(countAllTreeSquares("###.", 2) == 0);

    // Axis-aligned and 45-degree squares.
    CHECK(countAllTreeSquares("####", 2) == 1);
    CHECK(countAllTreeSquares(".#."
                              "#.#"
                              ".#.",
                              3) == 1);

    // Rectangular grid with a diamond touching the left, top and bottom boundaries.
    CHECK(countAllTreeSquares(".#....."
                              "#.#...."
                              ".#.....",
                              7) == 1);

    // Non-square rectangle (side vectors (2, 2) and (-1, 1)) and a rhombus.
    CHECK(countAllTreeSquares(".#.."
                              "#..."
                              "...#"
                              "..#.",
                              4) == 0);
    CHECK(countAllTreeSquares("..#.."
                              "#...#"
                              "..#..",
                              5) == 0);

    // Diagonal (0,0)-(1,2) has no lattice-point square; truncating its half-vertices would hit (0,1), (1,0).
    const std::string_view oddDiagonal = "##"
                                         "#."
                                         ".#";
    CHECK(countAllTreeSquares(oddDiagonal, 2) == 0);
    CHECK(referenceDiagonalCount(oddDiagonal, 2) == 0);

    // Side (0,0)->(1,1) puts a corner at x = -1; a flat index would wrap it to (2,0), completing a false square.
    CHECK(countAllTreeSquares("#.#"
                              ".#."
                              "#..",
                              3) == 0);

    // Full grids: N^2 (N^2 - 1) / 12 squares.
    CHECK(countAllTreeSquares(std::string(49, '#'), 7) == 196);
    for (std::uint64_t n = 1; n <= 30; ++n) {
        CHECK(countAllTreeSquares(std::string(n * n, '#'), n) == n * n * (n * n - 1) / 12);
    }
}

void testPart2AllFourByFourGrids() {
    std::string cells(16, '.');
    for (unsigned mask = 0; mask < (1u << 16); ++mask) {
        for (std::size_t i = 0; i < cells.size(); ++i) {
            cells[i] = (mask >> i) & 1u ? '#' : '.';
        }
        const std::uint64_t count = countAllTreeSquares(cells, 4);
        CHECK(count == referenceDiagonalCount(cells, 4));
        CHECK(count == referenceSubsetCount(cells, 4));
        CHECK(count >= countTreeSquares(cells, 4));
    }
}

void testPart2GeneratedGrids() {
    std::mt19937 generator(2026); // fixed seed: deterministic grids
    const std::pair<std::size_t, std::size_t> sizes[] = {
        {1, 30}, {30, 1}, {3, 8}, {8, 3}, {6, 6}, {13, 21}, {21, 13}, {40, 40}, {64, 33}, {141, 141},
    };
    for (const auto [width, height] : sizes) {
        for (const unsigned treePercent : {0u, 3u, 7u, 25u, 60u, 100u}) {
            if (width * height > 2000 && treePercent > 7) {
                continue; // large dense maps are covered by the full-grid identity
            }
            const std::string cells = randomCells(generator, width, height, treePercent);
            const std::uint64_t count = countAllTreeSquares(cells, width);
            CHECK(count == referenceDiagonalCount(cells, width));
            if (width * height <= 64) {
                CHECK(count == referenceSubsetCount(cells, width));
            }
            checkInvariants(cells, width, height, count);
        }
    }
}

} // namespace

int main() {
    testDegenerateGrids();
    testFullGrids();
    testShapes();
    testAllFourByFourGrids();
    testGeneratedGrids();
    testParsing();
    testPart2Cases();
    testPart2AllFourByFourGrids();
    testPart2GeneratedGrids();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day03 tests passed\n";
    return EXIT_SUCCESS;
}
