#include "day06.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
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

using day06::Id;

day06::Graph parseText(const std::string& text) {
    std::istringstream stream(text);
    return day06::parseGraph(stream);
}

Id centerOf(const std::string& text) {
    return day06::findCenter(parseText(text));
}

// ---- Generated grids with known coordinates ----

struct Grid {
    std::size_t side = 0;
    std::vector<Id> ids; // ids[r * side + c]

    Id at(std::size_t r, std::size_t c) const { return ids[r * side + c]; }
    Id center() const { return at(side / 2, side / 2); }
};

// Distinct random IDs in [0, maxId].
Grid makeGrid(std::size_t side, std::mt19937_64& generator, Id maxId) {
    Grid grid{side, {}};
    std::unordered_set<Id> used;
    std::uniform_int_distribution<Id> pick(0, maxId);
    while (grid.ids.size() < side * side) {
        const Id id = pick(generator);
        if (used.insert(id).second) {
            grid.ids.push_back(id);
        }
    }
    return grid;
}

enum class Direction { Canonical, Reversed, Random, FromOddCell };

struct Serialization {
    Direction direction = Direction::Random;
    bool shuffleLines = true;
    bool shuffleNeighbors = true;
    std::size_t duplicates = 0;
    std::string_view lineEnd = "\n";
};

std::string serialize(const Grid& grid, std::mt19937_64& generator, const Serialization& options) {
    if (grid.side == 1) {
        return std::to_string(grid.ids[0]) + "-" + std::string(options.lineEnd);
    }
    // Each edge as (declaring light, neighbor). Canonical: declared by the upper / left cell.
    std::vector<std::pair<Id, Id>> edges;
    const auto add = [&](std::size_t r1, std::size_t c1, std::size_t r2, std::size_t c2) {
        std::pair<Id, Id> edge{grid.at(r1, c1), grid.at(r2, c2)};
        const bool firstIsOdd = (r1 + c1) % 2 == 1;
        if (options.direction == Direction::Reversed ||
            (options.direction == Direction::Random && generator() % 2 == 0) ||
            (options.direction == Direction::FromOddCell && !firstIsOdd)) {
            std::swap(edge.first, edge.second);
        }
        edges.push_back(edge);
    };
    for (std::size_t r = 0; r < grid.side; ++r) {
        for (std::size_t c = 0; c < grid.side; ++c) {
            if (c + 1 < grid.side) {
                add(r, c, r, c + 1);
            }
            if (r + 1 < grid.side) {
                add(r, c, r + 1, c);
            }
        }
    }
    const std::size_t distinct = edges.size();
    for (std::size_t i = 0; i < options.duplicates; ++i) {
        std::pair<Id, Id> edge = edges[generator() % distinct];
        if (generator() % 2 == 0) {
            std::swap(edge.first, edge.second);
        }
        edges.push_back(edge);
    }

    std::vector<std::pair<Id, std::vector<Id>>> lines;
    std::unordered_map<Id, std::size_t> lineOf;
    for (const auto& [light, neighbor] : edges) {
        const auto [entry, inserted] = lineOf.try_emplace(light, lines.size());
        if (inserted) {
            lines.push_back({light, {}});
        }
        lines[entry->second].second.push_back(neighbor);
    }
    if (options.shuffleLines) {
        std::shuffle(lines.begin(), lines.end(), generator);
    }
    std::string text;
    for (auto& [light, neighbors] : lines) {
        if (options.shuffleNeighbors) {
            std::shuffle(neighbors.begin(), neighbors.end(), generator);
        }
        text += std::to_string(light) + "-";
        for (std::size_t i = 0; i < neighbors.size(); ++i) {
            text += (i == 0 ? "" : ",") + std::to_string(neighbors[i]);
        }
        text += options.lineEnd;
    }
    return text;
}

// ---- Independent reference: own parser, coordinates reconstructed from two adjacent corners ----

std::map<Id, std::set<Id>> referenceAdjacency(const std::string& text) {
    std::map<Id, std::set<Id>> adjacency;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        const std::size_t dash = line.find('-');
        const Id light = std::stoull(line.substr(0, dash));
        adjacency[light];
        std::istringstream neighbors(line.substr(dash + 1));
        std::string token;
        while (std::getline(neighbors, token, ',')) {
            adjacency[light].insert(std::stoull(token));
            adjacency[std::stoull(token)].insert(light);
        }
    }
    return adjacency;
}

std::map<Id, std::size_t> referenceDistancesFrom(const std::map<Id, std::set<Id>>& adjacency, Id source) {
    std::map<Id, std::size_t> distance{{source, 0}};
    std::deque<Id> queue{source};
    while (!queue.empty()) {
        const Id current = queue.front();
        queue.pop_front();
        for (const Id next : adjacency.at(current)) {
            if (distance.emplace(next, distance.at(current) + 1).second) {
                queue.push_back(next);
            }
        }
    }
    return distance;
}

struct Coordinates {
    std::size_t side = 0;
    std::map<Id, std::pair<std::size_t, std::size_t>> position; // (row, column)
    std::vector<Id> corners;
};

// Corner A = (0, 0), adjacent corner B = (0, n-1): d_A = r + c and d_B = r + (n-1-c), so
// r = (d_A + d_B - (n-1)) / 2 and c = (d_A - d_B + (n-1)) / 2. The reconstruction is then checked to be
// a bijection onto the n x n cells whose edges are exactly the unit steps.
Coordinates referenceCoordinates(const std::string& text) {
    const std::map<Id, std::set<Id>> adjacency = referenceAdjacency(text);
    Coordinates result;
    while ((result.side + 1) * (result.side + 1) <= adjacency.size()) {
        ++result.side;
    }
    const std::size_t n = result.side;
    CHECK(n * n == adjacency.size());
    if (n == 1) {
        result.position[adjacency.begin()->first] = {0, 0};
        result.corners.push_back(adjacency.begin()->first);
        return result;
    }
    for (const auto& [light, neighbors] : adjacency) {
        if (neighbors.size() == 2) {
            result.corners.push_back(light);
        }
    }
    CHECK(result.corners.size() == 4);
    const Id cornerA = result.corners.at(0);
    const std::map<Id, std::size_t> fromA = referenceDistancesFrom(adjacency, cornerA);
    Id cornerB = cornerA;
    for (const Id corner : result.corners) {
        if (fromA.at(corner) == n - 1) {
            cornerB = corner;
            break;
        }
    }
    CHECK(cornerB != cornerA);
    const std::map<Id, std::size_t> fromB = referenceDistancesFrom(adjacency, cornerB);

    std::set<std::pair<std::size_t, std::size_t>> cells;
    for (const auto& [light, neighbors] : adjacency) {
        const std::size_t a = fromA.at(light);
        const std::size_t b = fromB.at(light);
        CHECK((a + b + n - 1) % 2 == 0 && a + b >= n - 1 && a + n - 1 >= b);
        const std::pair<std::size_t, std::size_t> cell{(a + b - (n - 1)) / 2, (a + n - 1 - b) / 2};
        CHECK(cell.first < n && cell.second < n);
        cells.insert(cell);
        result.position[light] = cell;
    }
    CHECK(cells.size() == n * n);
    for (const auto& [light, neighbors] : adjacency) {
        for (const Id neighbor : neighbors) {
            const auto [r1, c1] = result.position.at(light);
            const auto [r2, c2] = result.position.at(neighbor);
            CHECK((r1 > r2 ? r1 - r2 : r2 - r1) + (c1 > c2 ? c1 - c2 : c2 - c1) == 1);
        }
    }
    return result;
}

Id referenceCenter(const std::string& text) {
    const Coordinates coordinates = referenceCoordinates(text);
    const std::size_t middle = coordinates.side / 2;
    for (const auto& [light, cell] : coordinates.position) {
        if (cell.first == middle && cell.second == middle) {
            return light;
        }
    }
    CHECK(false);
    return 0;
}

// ---- Tests ----

void testExample() {
    const std::string example = "7-8\n6-9,8\n1-4,6\n5-7,6,2\n9-2,4\n3-1\n8-3\n";
    const day06::Graph graph = parseText(example);
    CHECK(graph.vertices.size() == 9);
    CHECK(graph.edgeCount == 12);
    CHECK(day06::findCenter(graph) == 6);
    CHECK(referenceCenter(example) == 6);

    // 4--9--2 / 1--6--5 / 3--8--7
    const Coordinates coordinates = referenceCoordinates(example);
    std::set<Id> corners(coordinates.corners.begin(), coordinates.corners.end());
    CHECK(corners == (std::set<Id>{4, 2, 3, 7}));
}

void testKnownSmallGrids() {
    // 3x3 with known coordinates and arbitrary IDs:
    //   500 -- 12 -- 9001
    //    |     |      |
    //    77 - 1000003 - 4
    //    |     |      |
    //    0  -- 31 -- 8
    const std::string grid3 = "500-12,77\n12-9001,1000003\n9001-4\n77-1000003,0\n1000003-4,31\n4-8\n0-31\n31-8\n";
    CHECK(centerOf(grid3) == 1000003);
    CHECK(referenceCenter(grid3) == 1000003);

    // Same grid, edges reversed, lines and neighbors reordered, CRLF, no trailing newline.
    CHECK(centerOf("8-31,4\r\n31-0,1000003\r\n4-1000003,9001\r\n0-77\r\n1000003-77,12\r\n9001-12\r\n77-500\r\n"
                   "12-500") == 1000003);

    // Lights appearing only as neighbors: the corners and the center never start a line.
    CHECK(centerOf("12-500,9001,1000003\n77-500,0,1000003\n4-9001,8,1000003\n31-0,8,1000003\n") == 1000003);

    // Duplicate declarations (identical, reversed, within one list) are ignored.
    const std::string duplicated = grid3 + "12-500\n500-12\n4-1000003,1000003\n1000003-4\n";
    const day06::Graph graph = parseText(duplicated);
    CHECK(graph.edgeCount == 12);
    for (const day06::Vertex& vertex : graph.vertices) {
        CHECK(vertex.degree == (vertex.id == 1000003 ? 4 : vertex.id == 500 || vertex.id == 9001 ||
                                                               vertex.id == 0 || vertex.id == 8
                                                           ? 2
                                                           : 3));
    }
    CHECK(day06::findCenter(graph) == 1000003);

    // 1x1 grid: an isolated light declared as "ID-".
    CHECK(centerOf("42-\n") == 42);
    CHECK(centerOf("\n18446744073709551615-\n\n") == std::numeric_limits<Id>::max());
}

void testGeneratedGrids() {
    std::mt19937_64 generator(2026); // fixed seed: deterministic grids
    constexpr Id maxIds[] = {2026, 1'000'000, std::numeric_limits<Id>::max()};
    for (const std::size_t side : {1, 3, 5, 7, 9, 11, 21, 41}) {
        for (int sample = 0; sample < 6; ++sample) {
            const Grid grid = makeGrid(side, generator, std::max<Id>(maxIds[sample % 3], side * side * 2));
            for (const Direction direction :
                 {Direction::Canonical, Direction::Reversed, Direction::Random, Direction::FromOddCell}) {
                Serialization options;
                options.direction = direction;
                options.duplicates = sample % 2 == 0 ? 0 : side * 2;
                options.lineEnd = sample % 3 == 0 ? "\r\n" : "\n";
                const std::string text = serialize(grid, generator, options);
                const day06::Graph graph = parseText(text);
                CHECK(graph.vertices.size() == side * side);
                CHECK(graph.edgeCount == 2 * side * (side - 1));
                CHECK(day06::findCenter(graph) == grid.center());
                CHECK(referenceCenter(text) == grid.center());
            }
        }
    }
}

void testInvariants() {
    std::mt19937_64 generator(6);
    for (const std::size_t side : {3, 5, 7, 15, 41}) {
        const Grid grid = makeGrid(side, generator, 1'000'000'000);
        const std::size_t n = side;
        const std::string text = serialize(grid, generator, {});

        // Reordering lines / neighbors and reversing every declaration change nothing.
        for (int reorder = 0; reorder < 5; ++reorder) {
            CHECK(centerOf(serialize(grid, generator, {})) == grid.center());
        }
        CHECK(centerOf(serialize(grid, generator, {Direction::Reversed, false, false})) == grid.center());

        // Consistent renaming changes only the label of the same cell.
        Grid renamed = grid;
        for (Id& id : renamed.ids) {
            id = id * 3 + 7; // injective on the generated range
        }
        CHECK(centerOf(serialize(renamed, generator, {})) == grid.center() * 3 + 7);

        // The center is equidistant (n - 1 steps) from all four corners.
        const std::map<Id, std::set<Id>> adjacency = referenceAdjacency(text);
        for (const Id corner : {grid.at(0, 0), grid.at(0, n - 1), grid.at(n - 1, 0), grid.at(n - 1, n - 1)}) {
            CHECK(referenceDistancesFrom(adjacency, corner).at(grid.center()) == n - 1);
        }

        // Boundary distances equal min(r, c, n-1-r, n-1-c); the center is the unique maximum.
        const day06::Graph graph = parseText(text);
        const std::vector<std::uint32_t> distance = day06::boundaryDistances(graph);
        std::unordered_map<Id, std::size_t> cellOf;
        for (std::size_t cell = 0; cell < grid.ids.size(); ++cell) {
            cellOf[grid.ids[cell]] = cell;
        }
        std::size_t deepest = 0;
        for (std::size_t v = 0; v < graph.vertices.size(); ++v) {
            const std::size_t cell = cellOf.at(graph.vertices[v].id);
            const std::size_t r = cell / n;
            const std::size_t c = cell % n;
            CHECK(distance[v] == std::min({r, c, n - 1 - r, n - 1 - c}));
            if (distance[v] == (n - 1) / 2) {
                ++deepest;
                CHECK(graph.vertices[v].id == grid.center());
            }
        }
        CHECK(deepest == 1);
    }
}

void testInvalidInput() {
    // Empty input.
    for (const char* text : {"", "\n", "\r\n\r\n"}) {
        CHECK_THROWS(std::invalid_argument, parseText(text));
    }
    // Malformed lines and IDs.
    for (const char* text : {"5", "-5", "5-a", "a-5", "5-6,", "5-,6", "5--6", "5-6-7", "5 -6", "5-6 ", " 5-6",
                             "5-6;7", "+5-6", "5-+6", "05-6", "5-06", "5-6,,7", "5-1e3",
                             "18446744073709551616-1", "1-18446744073709551616"}) {
        CHECK_THROWS(std::invalid_argument, parseText(text));
    }
    // Self-loops and more than four neighbors.
    CHECK_THROWS(std::invalid_argument, parseText("5-5"));
    CHECK_THROWS(std::invalid_argument, parseText("1-2\n3-4,3"));
    CHECK_THROWS(std::invalid_argument, parseText("1-2,3,4,5,6"));
    CHECK_THROWS(std::invalid_argument, parseText("1-2,3,4\n5-1\n6-1"));

    // Even-sized grids have no unique center.
    std::mt19937_64 generator(8);
    for (const std::size_t side : {2, 4, 6}) {
        const std::string text = serialize(makeGrid(side, generator, 1000), generator, {});
        CHECK(parseText(text).vertices.size() == side * side);
        CHECK_THROWS(std::invalid_argument, centerOf(text));
    }

    // Not square grids: wrong vertex count, wrong edge count, disconnected / no unique deepest light.
    CHECK_THROWS(std::invalid_argument, centerOf("1-2\n"));                                  // 2 lights
    CHECK_THROWS(std::invalid_argument, centerOf("1-2\n2-3\n3-4\n4-5\n5-6\n6-7\n7-8\n8-9\n")); // 9-light path
    // K5 minus one edge (9 edges) plus a separate 4-light path (3 edges): 9 lights, 12 edges.
    CHECK_THROWS(std::invalid_argument, centerOf("1-2,3,4,5\n2-3,4,5\n3-4,5\n6-7\n7-8\n8-9\n"));
    // Two isolated lights cannot form a grid.
    CHECK_THROWS(std::invalid_argument, centerOf("1-\n2-\n"));
}

// ---- Part 2: placing the grid in the plane ----

using day06::Anchor;
using day06::Coordinate;
using day06::Point;

const std::string exampleText = "7-8\n6-9,8\n1-4,6\n5-7,6,2\n9-2,4\n3-1\n8-3\n";
const std::vector<Anchor> exampleAnchors{{1, {11, 20}}, {2, {10, 22}}, {3, {12, 20}}};

// Matching at compile time, with the example's lights in the frame 4 = (0, 0): 1 = (1, 0), 2 = (0, 2),
// 3 = (2, 0). Only the identity orientation translated by (10, 20) fits.
constexpr std::array<Point, 3> exampleLocals{{{1, 0}, {0, 2}, {2, 0}}};
constexpr std::array<Anchor, 3> exampleAnchorArray{{{1, {11, 20}}, {2, {10, 22}}, {3, {12, 20}}}};
static_assert(day06::matchingTransforms(exampleLocals, exampleAnchorArray).count == 1);
static_assert(day06::matchingTransforms(exampleLocals, exampleAnchorArray).items[0].apply({2, 2}) == Point{12, 22});
static_assert(day06::matchingTransforms(std::span(exampleLocals).first(1), std::span(exampleAnchorArray).first(1))
                  .count == 8); // one anchor fixes only the translation
static_assert(day06::matchingTransforms(std::span(exampleLocals).first(2), std::span(exampleAnchorArray).first(2))
                  .count == 1); // offset (-1, 2) with |dr| != |dc| already fixes the orientation
// Two anchors on a diagonal: the reflection across that diagonal also fits.
constexpr std::array<Point, 2> diagonalLocals{{{0, 0}, {1, 1}}};
constexpr std::array<Anchor, 2> diagonalAnchors{{{1, {5, 5}}, {2, {6, 6}}}};
static_assert(day06::matchingTransforms(diagonalLocals, diagonalAnchors).count == 2);

Point locateIn(const std::string& text, const std::vector<Anchor>& anchors, Id target) {
    return day06::locate(parseText(text), anchors, target);
}

// Independent orientation set: every 2x2 integer matrix with entries in {-1, 0, 1} whose columns are
// orthonormal. (x, y) = (m[0] * r + m[1] * c, m[2] * r + m[3] * c).
using Matrix = std::array<Coordinate, 4>;

std::vector<Matrix> orthogonalMatrices() {
    std::vector<Matrix> matrices;
    for (int code = 0; code < 81; ++code) {
        Matrix m{};
        for (int i = 0, rest = code; i < 4; ++i, rest /= 3) {
            m[i] = rest % 3 - 1;
        }
        if (m[0] * m[0] + m[2] * m[2] == 1 && m[1] * m[1] + m[3] * m[3] == 1 && m[0] * m[1] + m[2] * m[3] == 0) {
            matrices.push_back(m);
        }
    }
    return matrices;
}

Point applyMatrix(const Matrix& m, Point local, Point translation) {
    return {m[0] * local.x + m[1] * local.y + translation.x, m[2] * local.x + m[3] * local.y + translation.y};
}

// Independent reconstruction from local square topology: walk two sides from a corner, then fill every
// cell (r, c) as the unique common neighbor of (r-1, c) and (r, c-1) other than (r-1, c-1).
std::map<Id, Point> squareReconstruction(const std::map<Id, std::set<Id>>& adjacency) {
    std::size_t n = 0;
    while ((n + 1) * (n + 1) <= adjacency.size()) {
        ++n;
    }
    CHECK(n * n == adjacency.size());
    std::vector<std::vector<Id>> cell(n, std::vector<Id>(n));
    Id corner = adjacency.begin()->first;
    for (const auto& [light, neighbors] : adjacency) {
        if (neighbors.size() == 2) {
            corner = light;
            break;
        }
    }
    cell[0][0] = corner;
    if (n >= 2) {
        const std::set<Id>& first = adjacency.at(corner);
        const auto walkSide = [&](Id start, bool alongRow) {
            Id previous = corner;
            Id current = start;
            for (std::size_t i = 1; i < n; ++i) {
                (alongRow ? cell[0][i] : cell[i][0]) = current;
                if (i + 1 == n) {
                    break;
                }
                std::vector<Id> next; // the side continues through the other neighbor with degree < 4
                for (const Id w : adjacency.at(current)) {
                    if (w != previous && adjacency.at(w).size() < 4) {
                        next.push_back(w);
                    }
                }
                CHECK(next.size() == 1);
                previous = current;
                current = next.at(0);
            }
        };
        walkSide(*first.begin(), true);
        walkSide(*std::next(first.begin()), false);
        for (std::size_t r = 1; r < n; ++r) {
            for (std::size_t c = 1; c < n; ++c) {
                std::vector<Id> common;
                const std::set<Id>& up = adjacency.at(cell[r - 1][c]);
                const std::set<Id>& left = adjacency.at(cell[r][c - 1]);
                std::set_intersection(up.begin(), up.end(), left.begin(), left.end(), std::back_inserter(common));
                std::erase(common, cell[r - 1][c - 1]);
                CHECK(common.size() == 1);
                cell[r][c] = common.at(0);
            }
        }
    }

    std::map<Id, Point> local;
    for (std::size_t r = 0; r < n; ++r) {
        for (std::size_t c = 0; c < n; ++c) {
            local[cell[r][c]] = {static_cast<Coordinate>(r), static_cast<Coordinate>(c)};
        }
    }
    CHECK(local.size() == n * n); // a bijection onto the n x n cells
    for (const auto& [light, neighbors] : adjacency) {
        for (const Id neighbor : neighbors) {
            const Point a = local.at(light);
            const Point b = local.at(neighbor);
            CHECK(std::abs(a.x - b.x) + std::abs(a.y - b.y) == 1); // every edge is a unit step
        }
    }
    return local;
}

// All positions of `target` over the placements fitting every anchor (empty: inconsistent; >1: ambiguous).
std::set<std::pair<Coordinate, Coordinate>> referenceTargets(const std::map<Id, Point>& local,
                                                             const std::vector<Anchor>& anchors, Id target) {
    std::set<std::pair<Coordinate, Coordinate>> positions;
    for (const Matrix& m : orthogonalMatrices()) {
        const Point first = applyMatrix(m, local.at(anchors[0].id), {});
        const Point translation{anchors[0].position.x - first.x, anchors[0].position.y - first.y};
        bool fits = true;
        for (const Anchor& anchor : anchors) {
            fits = fits && applyMatrix(m, local.at(anchor.id), translation) == anchor.position;
        }
        if (fits) {
            const Point p = applyMatrix(m, local.at(target), translation);
            positions.insert({p.x, p.y});
        }
    }
    return positions;
}

std::set<std::pair<Coordinate, Coordinate>> referenceTargets(const std::string& text,
                                                             const std::vector<Anchor>& anchors, Id target) {
    return referenceTargets(squareReconstruction(referenceAdjacency(text)), anchors, target);
}

void testPart2Example() {
    CHECK(centerOf(exampleText) == 6);
    CHECK(locateIn(exampleText, exampleAnchors, 7) == (Point{12, 22}));
    CHECK(referenceTargets(exampleText, exampleAnchors, 7) == (std::set<std::pair<Coordinate, Coordinate>>{{12, 22}}));
    // Every light of the example: 4 9 2 / 1 6 5 / 3 8 7 placed at x = 10 + row, y = 20 + column.
    const std::map<Id, Point> expected{{4, {10, 20}}, {9, {10, 21}}, {2, {10, 22}}, {1, {11, 20}}, {6, {11, 21}},
                                       {5, {11, 22}}, {3, {12, 20}}, {8, {12, 21}}, {7, {12, 22}}};
    for (const auto& [light, position] : expected) {
        CHECK(locateIn(exampleText, exampleAnchors, light) == position); // includes the anchors themselves
    }
    // Reordered lines and neighbors, reversed declarations, CRLF.
    CHECK(locateIn("8-7,3\r\n2-9,5\r\n4-1,9\r\n6-5,1,9,8\r\n7-5\r\n1-3", exampleAnchors, 7) == (Point{12, 22}));
}

void testOrientationTable() {
    std::set<std::array<Coordinate, 4>> fromTable;
    int reflections = 0;
    for (const day06::Orientation& orientation : day06::orientations) {
        const Point ex = orientation.apply({1, 0});
        const Point ey = orientation.apply({0, 1});
        fromTable.insert({ex.x, ey.x, ex.y, ey.y}); // as a matrix acting on (r, c)
        reflections += orientation.isReflection() ? 1 : 0;
        CHECK(orientation.isReflection() == (ex.x * ey.y - ey.x * ex.y < 0));
    }
    const std::vector<Matrix> matrices = orthogonalMatrices();
    CHECK(matrices.size() == 8);
    CHECK((fromTable == std::set<std::array<Coordinate, 4>>(matrices.begin(), matrices.end())));
    CHECK(reflections == 4);
}

void testPart2Contract() {
    // A single anchor fixes only the translation: only the anchor itself is determined.
    CHECK(locateIn(exampleText, {{1, {11, 20}}}, 1) == (Point{11, 20}));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, {{1, {11, 20}}}, 7));
    // Anchors on one grid line (column 4-1-3) leave the reflection across it free: lights on that line are
    // determined, others are not.
    const std::vector<Anchor> collinear{{1, {11, 20}}, {3, {12, 20}}};
    CHECK(locateIn(exampleText, collinear, 4) == (Point{10, 20}));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, collinear, 7));
    CHECK(referenceTargets(exampleText, collinear, 7).size() == 2);
    // Inconsistent anchors: wrong distance, swapped, conflicting duplicate.
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, {{1, {11, 20}}, {2, {10, 22}}, {3, {13, 20}}}, 7));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, {{1, {12, 20}}, {2, {10, 22}}, {3, {11, 20}}}, 7));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, {{1, {11, 20}}, {1, {11, 21}}}, 1));
    CHECK(referenceTargets(exampleText, {{1, {11, 20}}, {2, {10, 22}}, {3, {13, 20}}}, 7).empty());
    // Missing anchor or target, no anchors, coordinates out of range.
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, {{1, {11, 20}}, {99, {0, 0}}}, 7));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, exampleAnchors, 99));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, {}, 7));
    CHECK(locateIn(exampleText, {{1, {Coordinate{1} << 62, -(Coordinate{1} << 62)}}}, 1) ==
          (Point{Coordinate{1} << 62, -(Coordinate{1} << 62)}));
    CHECK_THROWS(std::invalid_argument, locateIn(exampleText, {{1, {(Coordinate{1} << 62) + 1, 0}}}, 1));
    // 1x1 grid; Part 2 also works for even-sized grids (no center needed).
    CHECK(locateIn("42-\n", {{42, {-5, 7}}}, 42) == (Point{-5, 7}));
    CHECK(locateIn("1-2,3\n4-2,3\n", {{1, {0, 0}}, {2, {0, 1}}, {3, {-1, 0}}}, 4) == (Point{-1, 1}));
    // Invalid corner choices for the local frame.
    const day06::Graph graph = parseText(exampleText);
    const std::vector<day06::Index> lights{0};
    CHECK_THROWS(std::invalid_argument, day06::localCoordinates(graph, lights, 4, 0));
    CHECK_THROWS(std::invalid_argument, day06::localCoordinates(graph, lights, 0, 2));
}

// Generated grids: known cell (r, c) of every light, all eight orientations, several translations, random
// anchors and targets; checked against the generator (oracle) and the independent reference.
void testPart2Generated() {
    std::mt19937_64 generator(26);
    const std::vector<Matrix> matrices = orthogonalMatrices();
    std::size_t determined = 0;
    std::size_t ambiguous = 0;
    for (const std::size_t side : {1, 2, 3, 4, 5, 8, 9, 21, 41}) {
        const Grid grid = makeGrid(side, generator, side % 2 == 0 ? Id{5'000'000} : std::numeric_limits<Id>::max());
        const std::string text = serialize(grid, generator, {});
        const day06::Graph graph = parseText(text);
        const std::map<Id, Point> local = squareReconstruction(referenceAdjacency(text));
        const auto n = static_cast<Coordinate>(side);
        for (const Matrix& m : matrices) {
            for (const Point translation : {Point{0, 0}, Point{1000, 37}, Point{-500, -9000}, Point{-n, 3},
                                            Point{static_cast<Coordinate>(generator() % 2001) - 1000,
                                                  static_cast<Coordinate>(generator() % 2001) - 1000}}) {
                const auto truth = [&](std::size_t cell) {
                    return applyMatrix(m, {static_cast<Coordinate>(cell / side), static_cast<Coordinate>(cell % side)},
                                       translation);
                };
                std::vector<Anchor> anchors;
                for (int k = 0; k < 3; ++k) {
                    const std::size_t cell = generator() % grid.ids.size();
                    anchors.push_back({grid.ids[cell], truth(cell)});
                }
                // Targets: corners, an edge midpoint, the middle, an anchor, a random light.
                const std::size_t last = side - 1;
                for (const std::size_t cell : {std::size_t{0}, last, last * side, last * side + last, side / 2,
                                               (side / 2) * side + side / 2, std::size_t(generator() % grid.ids.size())}) {
                    const Id target = grid.ids[cell];
                    const auto positions = referenceTargets(local, anchors, target);
                    CHECK(!positions.empty());
                    if (positions.size() == 1) {
                        ++determined;
                        const Point expected = truth(cell);
                        CHECK(day06::locate(graph, anchors, target) == expected);
                        CHECK(*positions.begin() == std::make_pair(expected.x, expected.y));
                    } else {
                        ++ambiguous;
                        CHECK_THROWS(std::invalid_argument, day06::locate(graph, anchors, target));
                    }
                }
                const Id anchorTarget = anchors[1].id;
                CHECK(day06::locate(graph, anchors, anchorTarget) == anchors[1].position);
            }
        }
    }
    CHECK(determined > ambiguous); // random anchors are rarely collinear
    CHECK(ambiguous > 0);               // ... but the ambiguous path is exercised
}

// Every (origin corner, adjacent corner) frame, reordered / reversed input and renamed IDs give the same
// global position.
void testPart2Invariance() {
    std::mt19937_64 generator(62);
    for (const std::size_t side : {3, 5, 7, 41}) { // side 2: these anchors only share a diagonal
        const Grid grid = makeGrid(side, generator, 1'000'000'000);
        const std::vector<Anchor> anchors{{grid.at(0, 1), {-3, 4}}, {grid.at(side - 1, 0), {-3 - Coordinate(side) + 1, 3}},
                                          {grid.at(1, 0), {-4, 3}}};
        // Truth: (r, c) -> (-3 - r, 3 + c) fits all three anchors (a reflection).
        const Id target = grid.at(side - 1, side - 1);
        const Point expected{-3 - Coordinate(side) + 1, 3 + Coordinate(side) - 1};
        const std::string text = serialize(grid, generator, {});
        const day06::Graph graph = parseText(text);
        CHECK(day06::locate(graph, anchors, target) == expected);

        std::vector<Id> ids;
        for (const Anchor& anchor : anchors) {
            ids.push_back(anchor.id);
        }
        ids.push_back(target);
        const std::vector<day06::Index> lights = day06::indicesOf(graph, ids);
        std::set<std::pair<Coordinate, Coordinate>> origins;
        for (std::size_t origin = 0; origin < 4; ++origin) {
            for (std::size_t adjacent = 0; adjacent < 2; ++adjacent) {
                const std::vector<Point> locals = day06::localCoordinates(graph, lights, origin, adjacent);
                const day06::TransformSet matches =
                    day06::matchingTransforms(std::span(locals).first(anchors.size()), anchors);
                CHECK(matches.count == 1);
                CHECK(matches.count > 0 && matches.items[0].apply(locals.back()) == expected);
                origins.insert({locals.back().x, locals.back().y});
            }
        }
        CHECK(origins.size() == 4); // the target corner appears at each of the 4 local corners

        // Frame contract for every light: origin corner (0, 0), chosen adjacent corner (0, n-1), the other
        // adjacent corner (n-1, 0), opposite corner (n-1, n-1); a bijection onto the cells with unit edges.
        std::vector<day06::Index> all(graph.vertices.size());
        for (day06::Index v = 0; v < all.size(); ++v) {
            all[v] = v;
        }
        std::vector<day06::Index> corners;
        for (day06::Index v = 0; v < all.size(); ++v) {
            if (graph.vertices[v].degree == 2) {
                corners.push_back(v);
            }
        }
        std::unordered_map<Id, std::size_t> cellOf;
        for (std::size_t cell = 0; cell < grid.ids.size(); ++cell) {
            cellOf[grid.ids[cell]] = cell;
        }
        const auto rowOf = [&](day06::Index v) { return cellOf.at(graph.vertices[v].id) / side; };
        const auto columnOf = [&](day06::Index v) { return cellOf.at(graph.vertices[v].id) % side; };
        const auto edge = static_cast<Coordinate>(side - 1);
        for (std::size_t origin = 0; origin < 4; ++origin) {
            const day06::Index o = corners[origin];
            std::vector<day06::Index> adjacentCorners; // share a true row or column with the origin
            for (const day06::Index c : corners) {
                if (c != o && (rowOf(c) == rowOf(o) || columnOf(c) == columnOf(o))) {
                    adjacentCorners.push_back(c);
                }
            }
            CHECK(adjacentCorners.size() == 2);
            for (std::size_t adjacent = 0; adjacent < 2; ++adjacent) {
                const std::vector<Point> locals = day06::localCoordinates(graph, all, origin, adjacent);
                CHECK(locals[o] == (Point{0, 0}));
                CHECK(locals[adjacentCorners[adjacent]] == (Point{0, edge}));
                CHECK(locals[adjacentCorners[1 - adjacent]] == (Point{edge, 0}));
                std::set<std::pair<Coordinate, Coordinate>> cells;
                for (day06::Index v = 0; v < all.size(); ++v) {
                    CHECK(locals[v].x >= 0 && locals[v].x <= edge && locals[v].y >= 0 && locals[v].y <= edge);
                    cells.insert({locals[v].x, locals[v].y});
                    for (const day06::Index w : graph.vertices[v].adjacent()) {
                        CHECK(std::abs(locals[v].x - locals[w].x) + std::abs(locals[v].y - locals[w].y) == 1);
                    }
                }
                CHECK(cells.size() == all.size());
                CHECK(cells.contains({edge, edge}));
            }
        }

        for (const Direction direction : {Direction::Canonical, Direction::Reversed, Direction::FromOddCell}) {
            CHECK(locateIn(serialize(grid, generator, {direction, true, true, side}), anchors, target) == expected);
        }
        Grid renamed = grid;
        for (Id& id : renamed.ids) {
            id = id * 5 + 11;
        }
        std::vector<Anchor> renamedAnchors = anchors;
        for (Anchor& anchor : renamedAnchors) {
            anchor.id = anchor.id * 5 + 11;
        }
        CHECK(locateIn(serialize(renamed, generator, {}), renamedAnchors, target * 5 + 11) == expected);
    }
}

} // namespace

int main() {
    testExample();
    testKnownSmallGrids();
    testGeneratedGrids();
    testInvariants();
    testInvalidInput();
    testPart2Example();
    testOrientationTable();
    testPart2Contract();
    testPart2Generated();
    testPart2Invariance();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day06 tests passed\n";
    return EXIT_SUCCESS;
}
