#include "day10.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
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

using day10::Region;
using day10::Tile;
using day10::UnsupportedLayout;
using day10::Unreachable;

constexpr std::uint64_t uint64Max = std::numeric_limits<std::uint64_t>::max();

constexpr std::string_view example = "###################\n"
                                     "#@#...#@....#@....#\n"
                                     "#.#.#.#.###.#.#####\n"
                                     "#...#.#.#.#.#.#...#\n"
                                     "#.#####.#.#.#.#.#.#\n"
                                     "#....S#...#S#...#S#\n"
                                     "###################\n"
                                     "\n"
                                     "#########################\n"
                                     "#@..#.#@....#@..#.#@....#\n"
                                     "#.###.#.#####.#.#.#####.#\n"
                                     "#.....#.#...#.#.#.#.#...#\n"
                                     "#####.#.#.###.###.###.###\n"
                                     "#....S#....S#....S#....S#\n"
                                     "#########################\n"
                                     "\n"
                                     "#########################\n"
                                     "#@..#...#@....#.#@......#\n"
                                     "#.#.#.#.#.#####.#.#.#####\n"
                                     "#.#...#.#.#.....#.#.....#\n"
                                     "#.#######.#.###.#.#####.#\n"
                                     "#...#...#.#...#.#.#...#.#\n"
                                     "#.#.#.###.###.#.#.###.#.#\n"
                                     "#.#....S#.....#S#...#..S#\n"
                                     "#########################\n";

// ---- Compile-time checks ----

static_assert(day10::part1(day10::parseRegions(example)) == 48384);
static_assert(day10::regionMinimum(day10::parseRegions("@.S").front()) == 2);
static_assert(day10::checkedMultiply(1ull << 32, (1ull << 32) - 1) == uint64Max - ((1ull << 32) - 1));

bool contains(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

template <typename Exception, typename Function>
std::string messageOf(Function&& function) {
    try {
        function();
    } catch (const Exception& error) {
        return error.what();
    } catch (...) {
        return "<other exception>";
    }
    return "<no exception>";
}

std::vector<std::string> rowsOf(const Region& region) {
    std::vector<std::string> rows(region.height, std::string(region.width, '?'));
    for (std::size_t i = 0; i < region.tiles.size(); ++i) {
        constexpr std::array<char, 4> symbols{'#', '.', '@', 'S'};
        rows[i / region.width][i % region.width] = symbols[static_cast<std::size_t>(region.tiles[i])];
    }
    return rows;
}

Region regionOf(const std::vector<std::string>& rows) {
    std::string text;
    for (const std::string& row : rows) {
        text += row;
        text += '\n';
    }
    const std::vector<Region> regions = day10::parseRegions(text);
    if (regions.size() != 1) {
        throw std::logic_error("expected exactly one region");
    }
    return regions.front();
}

std::uint64_t minimumOf(std::string_view text) { return day10::regionMinimum(day10::parseRegions(text).at(0)); }

// ---- Independent reference: label propagation for components, relaxation for distances ----
//
// Components: every walkable tile starts with its own index as label and repeatedly takes the smallest
// label among itself and its walkable neighbors until nothing changes. Distances: Bellman-Ford style
// sweeps (d = min(d, neighbor + 1)) until nothing changes. Neither uses a queue or the production graph.

constexpr int infinity = std::numeric_limits<int>::max() / 2;

struct Grid {
    int height = 0;
    int width = 0;
    std::vector<std::string> rows;
    bool open(int r, int c) const { return r >= 0 && c >= 0 && r < height && c < width && rows[r][c] != '#'; }
};

Grid gridOf(const std::vector<std::string>& rows) {
    return Grid{static_cast<int>(rows.size()), static_cast<int>(rows.empty() ? 0 : rows[0].size()), rows};
}

constexpr std::array<std::pair<int, int>, 4> offsets{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};

std::vector<int> referenceLabels(const Grid& grid) {
    std::vector<int> label(static_cast<std::size_t>(grid.height * grid.width), -1);
    for (int r = 0; r < grid.height; ++r) {
        for (int c = 0; c < grid.width; ++c) {
            if (grid.open(r, c)) {
                label[r * grid.width + c] = r * grid.width + c;
            }
        }
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (int r = 0; r < grid.height; ++r) {
            for (int c = 0; c < grid.width; ++c) {
                for (const auto& [dr, dc] : offsets) {
                    if (grid.open(r, c) && grid.open(r + dr, c + dc)) {
                        int& mine = label[r * grid.width + c];
                        const int theirs = label[(r + dr) * grid.width + c + dc];
                        if (theirs < mine) {
                            mine = theirs;
                            changed = true;
                        }
                    }
                }
            }
        }
    }
    return label;
}

// Distance from every tile to (targetRow, targetColumn).
std::vector<int> referenceDistances(const Grid& grid, int targetRow, int targetColumn) {
    std::vector<int> distance(static_cast<std::size_t>(grid.height * grid.width), infinity);
    distance[targetRow * grid.width + targetColumn] = 0;
    for (bool changed = true; changed;) {
        changed = false;
        for (int r = 0; r < grid.height; ++r) {
            for (int c = 0; c < grid.width; ++c) {
                for (const auto& [dr, dc] : offsets) {
                    if (grid.open(r, c) && grid.open(r + dr, c + dc)) {
                        const int via = distance[(r + dr) * grid.width + c + dc] + 1;
                        if (via < distance[r * grid.width + c]) {
                            distance[r * grid.width + c] = via;
                            changed = true;
                        }
                    }
                }
            }
        }
    }
    return distance;
}

enum class Outcome { solved, unreachable, unsupported };

struct ReferenceResult {
    Outcome outcome = Outcome::solved;
    std::uint64_t minimum = 0;
    std::vector<int> distances; // per robot, robots in row-major order of their component's first tile
};

ReferenceResult referenceRegion(const std::vector<std::string>& rows) {
    const Grid grid = gridOf(rows);
    const std::vector<int> label = referenceLabels(grid);
    const int tiles = grid.height * grid.width;
    std::vector<int> robots(static_cast<std::size_t>(tiles), 0);
    std::vector<int> shelters(static_cast<std::size_t>(tiles), 0);
    std::vector<int> robotTile(static_cast<std::size_t>(tiles), -1);
    std::vector<int> shelterTile(static_cast<std::size_t>(tiles), -1);
    for (int t = 0; t < tiles; ++t) {
        const char symbol = rows[t / grid.width][t % grid.width];
        if (symbol == '@') {
            ++robots[label[t]];
            robotTile[label[t]] = t;
        } else if (symbol == 'S') {
            ++shelters[label[t]];
            shelterTile[label[t]] = t;
        }
    }
    ReferenceResult result;
    bool anyRobot = false;
    // The label of a component is its smallest tile index, so components are visited in the order of
    // their first tile, and the first problem found is the one production reports.
    for (int root = 0; root < tiles; ++root) {
        if (label[root] != root || robots[root] == 0) {
            continue;
        }
        anyRobot = true;
        if (robots[root] > 1 || shelters[root] > 1) {
            result.outcome = Outcome::unsupported;
            return result;
        }
        if (shelters[root] == 0) {
            result.outcome = Outcome::unreachable;
            return result;
        }
        const int s = shelterTile[root];
        const int r = robotTile[root];
        const int d = referenceDistances(grid, s / grid.width, s % grid.width)[r];
        result.distances.push_back(d);
        result.minimum += static_cast<std::uint64_t>(d);
    }
    if (!anyRobot) {
        result.outcome = Outcome::unsupported;
    }
    return result;
}

Outcome productionOutcome(const Region& region, std::uint64_t& minimum) {
    try {
        minimum = day10::regionMinimum(region);
        return Outcome::solved;
    } catch (const Unreachable&) {
        return Outcome::unreachable;
    } catch (const UnsupportedLayout&) {
        return Outcome::unsupported;
    }
}

// ---- Independent multi-robot reference: breadth-first search over joint robot positions ----
//
// One instruction moves one robot one tile into a walkable, unoccupied tile (moves into crystals or off
// the region change nothing and are never part of a minimum). The goal is every robot on a shelter;
// robots never share a tile, so their shelters are distinct. Returns -1 if the goal is unreachable.
long long jointMinimum(const std::vector<std::string>& rows) {
    const Grid grid = gridOf(rows);
    const int tiles = grid.height * grid.width;
    std::vector<int> start;
    for (int t = 0; t < tiles; ++t) {
        if (rows[t / grid.width][t % grid.width] == '@') {
            start.push_back(t);
        }
    }
    const std::size_t robots = start.size();
    std::size_t states = 1;
    for (std::size_t i = 0; i < robots; ++i) {
        states *= static_cast<std::size_t>(tiles);
    }
    if (states > 4'000'000) {
        throw std::logic_error("joint state space too large");
    }
    const auto encode = [&](const std::vector<int>& positions) {
        std::size_t code = 0;
        for (std::size_t i = robots; i-- > 0;) {
            code = code * static_cast<std::size_t>(tiles) + static_cast<std::size_t>(positions[i]);
        }
        return code;
    };
    const auto decode = [&](std::size_t code) {
        std::vector<int> positions(robots);
        for (std::size_t i = 0; i < robots; ++i) {
            positions[i] = static_cast<int>(code % static_cast<std::size_t>(tiles));
            code /= static_cast<std::size_t>(tiles);
        }
        return positions;
    };
    std::vector<int> distance(states, -1);
    std::vector<std::size_t> frontier{encode(start)};
    distance[frontier[0]] = 0;
    for (std::size_t head = 0; head < frontier.size(); ++head) {
        const std::size_t code = frontier[head];
        std::vector<int> positions = decode(code);
        const bool done = std::all_of(positions.begin(), positions.end(), [&](int t) {
            return rows[t / grid.width][t % grid.width] == 'S';
        });
        if (done) {
            return distance[code];
        }
        for (std::size_t i = 0; i < robots; ++i) {
            const int r = positions[i] / grid.width;
            const int c = positions[i] % grid.width;
            for (const auto& [dr, dc] : offsets) {
                if (!grid.open(r + dr, c + dc)) {
                    continue;
                }
                const int target = (r + dr) * grid.width + c + dc;
                if (std::find(positions.begin(), positions.end(), target) != positions.end()) {
                    continue;
                }
                const int previous = positions[i];
                positions[i] = target;
                const std::size_t next = encode(positions);
                positions[i] = previous;
                if (distance[next] < 0) {
                    distance[next] = distance[code] + 1;
                    frontier.push_back(next);
                }
            }
        }
    }
    return -1;
}

// ---- Generators ----

// A region of `blocks` side-by-side perfect mazes (randomized depth-first carving) of cellRows x
// cellColumns cells each; neighboring blocks share their border column. `openings` extra walls inside
// each block are removed to create cycles. Each block gets a robot and a shelter on distinct open
// tiles, except that a block may be left empty or with a lone shelter.
std::vector<std::string> mazeRegion(std::mt19937& rng, int blocks, int cellRows, int cellColumns, int openings,
                                    bool allowEmptyBlocks) {
    const int height = 2 * cellRows + 1;
    const int blockWidth = 2 * cellColumns;
    const int width = blocks * blockWidth + 1;
    std::vector<std::string> rows(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '#'));
    const auto uniform = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(rng); };

    for (int b = 0; b < blocks; ++b) {
        const int origin = b * blockWidth;
        std::vector<char> visited(static_cast<std::size_t>(cellRows * cellColumns), 0);
        std::vector<std::pair<int, int>> stack{{uniform(0, cellRows - 1), uniform(0, cellColumns - 1)}};
        visited[stack[0].first * cellColumns + stack[0].second] = 1;
        rows[2 * stack[0].first + 1][origin + 2 * stack[0].second + 1] = '.';
        while (!stack.empty()) {
            const auto [r, c] = stack.back();
            std::vector<std::pair<int, int>> options;
            for (const auto& [dr, dc] : offsets) {
                const int nr = r + dr;
                const int nc = c + dc;
                if (nr >= 0 && nc >= 0 && nr < cellRows && nc < cellColumns && !visited[nr * cellColumns + nc]) {
                    options.emplace_back(nr, nc);
                }
            }
            if (options.empty()) {
                stack.pop_back();
                continue;
            }
            const auto [nr, nc] = options[static_cast<std::size_t>(uniform(0, static_cast<int>(options.size()) - 1))];
            visited[nr * cellColumns + nc] = 1;
            rows[r + nr + 1][origin + c + nc + 1] = '.'; // the wall between the two cells
            rows[2 * nr + 1][origin + 2 * nc + 1] = '.';
            stack.emplace_back(nr, nc);
        }
        for (int i = 0; i < openings; ++i) { // remove an interior wall between two cells
            const int r = uniform(1, height - 2);
            const int c = uniform(origin + 1, origin + blockWidth - 1);
            if ((r % 2 == 1) != (c % 2 == 1)) {
                rows[r][c] = '.';
            }
        }

        std::vector<std::pair<int, int>> open;
        for (int r = 1; r < height - 1; ++r) {
            for (int c = origin + 1; c < origin + blockWidth; ++c) {
                if (rows[r][c] == '.') {
                    open.emplace_back(r, c);
                }
            }
        }
        std::shuffle(open.begin(), open.end(), rng);
        const int kind = allowEmptyBlocks ? uniform(0, 7) : 0; // 6: empty block, 7: lone shelter
        if (kind < 6 && open.size() >= 2) {
            rows[open[0].first][open[0].second] = '@';
            rows[open[1].first][open[1].second] = 'S';
        } else if (kind == 7) {
            rows[open[0].first][open[0].second] = 'S';
        }
    }
    return rows;
}

// A random grid without borders: each tile is a crystal, path, robot or shelter.
std::vector<std::string> randomGrid(std::mt19937& rng, int height, int width, int crystalPercent, int robotPercent,
                                    int shelterPercent) {
    std::vector<std::string> rows(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '.'));
    std::uniform_int_distribution<int> percent(0, 99);
    for (std::string& row : rows) {
        for (char& tile : row) {
            const int p = percent(rng);
            tile = p < crystalPercent                                  ? '#'
                   : p < crystalPercent + robotPercent                 ? '@'
                   : p < crystalPercent + robotPercent + shelterPercent ? 'S'
                                                                        : '.';
        }
    }
    return rows;
}

// ---- Tests ----

void testExample() {
    const std::vector<Region> regions = day10::parseRegions(example);
    CHECK(regions.size() == 3);
    CHECK(regions[0].height == 7 && regions[0].width == 19 && regions[0].firstLine == 1);
    CHECK(regions[1].height == 7 && regions[1].width == 25 && regions[1].firstLine == 9);
    CHECK(regions[2].height == 9 && regions[2].width == 25 && regions[2].firstLine == 17);
    CHECK((day10::regionMinima(regions) == std::vector<std::uint64_t>{28, 36, 48}));
    CHECK(day10::part1(regions) == 48384);

    // Region 2 has a robot-free single-tile component (row 4, column 20) next to four robot components.
    const day10::RegionGraph graph = day10::buildGraph(regions[1]);
    CHECK(graph.components.size() == 5);
    std::size_t robotFree = 0;
    for (const day10::Component& component : graph.components) {
        if (component.robots == 0) {
            ++robotFree;
            CHECK(component.size == 1 && component.shelters == 0);
            CHECK(day10::tileName(graph, component.first) == "row 4, column 20");
        }
    }
    CHECK(robotFree == 1);
    const std::vector<std::uint32_t> distance = day10::shelterDistances(graph, regions[1]);
    CHECK((day10::robotDistances(graph, distance) == std::vector<std::uint32_t>{8, 8, 8, 12}));

    for (const Region& region : regions) {
        const ReferenceResult reference = referenceRegion(rowsOf(region));
        CHECK(reference.outcome == Outcome::solved);
        CHECK(reference.minimum == day10::regionMinimum(region));
    }
}

void testSmallRegions() {
    // A single robot and shelter, adjacent or along straight corridors in either direction.
    CHECK(minimumOf("@S") == 1);
    CHECK(minimumOf("S@") == 1);
    CHECK(minimumOf("@......S") == 7);
    CHECK(minimumOf("S...@") == 4);
    CHECK(minimumOf("@\n.\n.\nS\n") == 3);
    CHECK(minimumOf("#####\n#@.S#\n#####\n") == 2);

    // Several isolated robots: their distances add up.
    CHECK(minimumOf("@S#S@") == 2);
    CHECK(minimumOf("@.S#@...S") == 6);
    CHECK(minimumOf("@.\nS.\n##\n.@\n.S\n") == 2);

    // Cycles and alternative paths: the direct row (6) beats the detour around the block (10).
    CHECK(minimumOf("#########\n"
                    "#@.....S#\n"
                    "#.#####.#\n"
                    "#.......#\n"
                    "#########\n") == 6);
    // Around a pillar: both ways have length 4.
    CHECK(minimumOf("#####\n#@..#\n#.#.#\n#..S#\n#####\n") == 4);
    // A ring where the shelter is next to the robot one way and 7 tiles the other way.
    CHECK(minimumOf("#####\n#@S.#\n#.#.#\n#...#\n#####\n") == 1);
    // The obvious direction is a dead end; the shelter is reached through the bottom corridor.
    CHECK(minimumOf("#######\n"
                    "#@..#S#\n"
                    "#.###.#\n"
                    "#.....#\n"
                    "#######\n") == 8);
    // An open room: Manhattan distance.
    CHECK(minimumOf("@....\n.....\n.....\n....S\n") == 7);

    // Robot-free components are allowed, whatever they contain.
    CHECK(minimumOf("@S#S") == 1);
    CHECK(minimumOf("@S#S.S#..") == 1);

    // Different region dimensions in one input: 1 x 2 and 3 x 1.
    CHECK(day10::part1(day10::parseRegions("@S\n\n@\n.\nS\n")) == 2);
    CHECK(day10::part1(day10::parseRegions("@S\n\n@.S\n\n#####\n#@..#\n#.#.#\n#..S#\n#####")) == 8);
}

void testUnsupportedLayouts() {
    // Unreachable shelters: a crystal, the region border or a missing shelter.
    const std::string blocked = messageOf<Unreachable>([] { minimumOf("@#S"); });
    CHECK(contains(blocked, "region 1 (line 1): the robot at row 1, column 1 cannot reach any shelter"));
    CHECK_THROWS(Unreachable, minimumOf("@.."));
    CHECK_THROWS(Unreachable, minimumOf("@S#.@"));
    CHECK_THROWS(Unreachable, minimumOf("S#\n#@\n"));  // diagonal neighbors are not connected
    CHECK_THROWS(Unreachable, minimumOf("@\n#\nS\n"));

    // Several robots in one component.
    const std::string shared = messageOf<UnsupportedLayout>([] { minimumOf("..\n@.\n.@\nSS\n"); });
    CHECK(contains(shared, "the robot at row 2, column 1 shares its connected area with 1 other robot(s)"));
    CHECK_THROWS(UnsupportedLayout, minimumOf("@@SS"));
    CHECK_THROWS(UnsupportedLayout, minimumOf("@.@.S"));
    // Several shelters reachable by one robot.
    const std::string choice = messageOf<UnsupportedLayout>([] { minimumOf("S@S"); });
    CHECK(contains(choice, "can reach 2 shelters"));
    // No robot at all.
    CHECK(contains(messageOf<UnsupportedLayout>([] { minimumOf("S..#"); }), "contains no robots"));
    CHECK_THROWS(UnsupportedLayout, minimumOf("###\n#.#\n###\n"));

    // The error names the region: the second region here starts on line 4.
    const std::string second = messageOf<Unreachable>([] { day10::part1(day10::parseRegions("@S\n\n\n@#S\n")); });
    CHECK(contains(second, "region 2 (line 4): the robot at row 1, column 1"));

    // Why sharing is not supported: in "@@SS" the robots must go to different shelters, so the true
    // minimum (4) exceeds the sum of nearest-shelter distances (2 + 1).
    CHECK(jointMinimum({"@@SS"}) == 4);
    // Here each robot simply takes the shelter on its side.
    CHECK(jointMinimum({"S@@S"}) == 2);
    CHECK(jointMinimum({"@S@"}) == -1); // one shelter for two robots
}

void testGraph() {
    const Region region = day10::parseRegions("#.@#\n.S.#\n##..\n").front();
    const day10::RegionGraph graph = day10::buildGraph(region);
    CHECK(graph.components.size() == 1);
    CHECK(graph.tileOf.size() == 7);
    CHECK(graph.components[0].first == 0 && graph.components[0].size == 7);
    CHECK(graph.components[0].robots == 1 && graph.components[0].shelters == 1);
    CHECK(graph.tileOf[0] == 1); // the first walkable tile in row-major order starts the component
    CHECK(graph.tileOf[graph.components[0].robot] == 2 && graph.tileOf[graph.components[0].shelter] == 5);
    // Tile 1 (row 0, column 1): up and left are blocked (border / crystal), down is tile 5, right tile 2.
    CHECK(graph.next[0][day10::up] == 0 && graph.next[0][day10::left] == 0);
    CHECK(graph.tileOf[graph.next[0][day10::down]] == 5 && graph.tileOf[graph.next[0][day10::right]] == 2);
    const std::vector<std::uint32_t> distance = day10::shelterDistances(graph, region);
    CHECK(distance[graph.components[0].robot] == 2);
    CHECK(distance[graph.components[0].shelter] == 0);

    // A component without a shelter has no distances.
    const Region split = day10::parseRegions("S.#..").front();
    const day10::RegionGraph splitGraph = day10::buildGraph(split);
    const std::vector<std::uint32_t> splitDistance = day10::shelterDistances(splitGraph, split);
    CHECK(splitGraph.components.size() == 2);
    CHECK((splitDistance == std::vector<std::uint32_t>{0, 1, day10::unreachable, day10::unreachable}));
}

// Structural invariants of a region's graph, checked against the grid and the reference labels.
void checkGraphInvariants(const Region& region) {
    const std::vector<std::string> rows = rowsOf(region);
    const Grid grid = gridOf(rows);
    const std::vector<int> label = referenceLabels(grid);
    const day10::RegionGraph graph = day10::buildGraph(region);
    const std::size_t tiles = region.tiles.size();

    std::vector<std::uint32_t> vertexOf(tiles, day10::noVertex);
    for (std::uint32_t v = 0; v < graph.tileOf.size(); ++v) {
        CHECK(graph.tileOf[v] < tiles && vertexOf[graph.tileOf[v]] == day10::noVertex);
        vertexOf[graph.tileOf[v]] = v;
    }
    std::size_t walkableTiles = 0;
    for (std::size_t t = 0; t < tiles; ++t) {
        walkableTiles += day10::walkable(region.tiles[t]) ? 1 : 0;
        CHECK(day10::walkable(region.tiles[t]) == (vertexOf[t] != day10::noVertex));
    }
    CHECK(graph.tileOf.size() == walkableTiles);

    std::uint32_t expectedFirst = 0;
    for (const day10::Component& component : graph.components) {
        CHECK(component.first == expectedFirst && component.size > 0);
        expectedFirst += component.size;
        const int componentLabel = label[graph.tileOf[component.first]];
        CHECK(static_cast<std::uint32_t>(componentLabel) == graph.tileOf[component.first]); // smallest tile
        std::uint32_t robots = 0;
        std::uint32_t shelters = 0;
        for (std::uint32_t v = component.first; v < component.first + component.size; ++v) {
            CHECK(label[graph.tileOf[v]] == componentLabel);
            robots += region.tiles[graph.tileOf[v]] == Tile::robot ? 1 : 0;
            shelters += region.tiles[graph.tileOf[v]] == Tile::shelter ? 1 : 0;
        }
        CHECK(component.robots == robots && component.shelters == shelters);
        CHECK((robots == 0) == (component.robot == day10::noVertex));
        CHECK((shelters == 0) == (component.shelter == day10::noVertex));
    }
    CHECK(expectedFirst == graph.tileOf.size());
    std::size_t referenceComponents = 0;
    for (std::size_t t = 0; t < tiles; ++t) {
        referenceComponents += label[t] == static_cast<int>(t) ? 1 : 0;
    }
    CHECK(graph.components.size() == referenceComponents);

    constexpr std::array<std::size_t, 4> opposite{day10::down, day10::up, day10::right, day10::left};
    for (std::uint32_t v = 0; v < graph.tileOf.size(); ++v) {
        const int r = static_cast<int>(graph.tileOf[v] / region.width);
        const int c = static_cast<int>(graph.tileOf[v] % region.width);
        for (std::size_t d = 0; d < 4; ++d) {
            const int nr = r + offsets[d].first;
            const int nc = c + offsets[d].second;
            const std::uint32_t w = graph.next[v][d];
            if (grid.open(nr, nc)) {
                CHECK(w == vertexOf[static_cast<std::size_t>(nr) * region.width + static_cast<std::size_t>(nc)]);
                CHECK(graph.next[w][opposite[d]] == v); // moves are reversible
            } else {
                CHECK(w == v); // blocked: the robot stays
            }
        }
    }
}

void testParsing() {
    const std::string lf = "@S\n\n#@\n#S\n";
    const std::string crlf = "@S\r\n\r\n#@\r\n#S\r\n";
    const std::string noFinalNewline = "@S\n\n#@\n#S";
    const std::string extraBlankLines = "\n\n@S\n\n\n\n#@\n#S\n\n\n";
    const std::string crlfBlankOnlyCarriageReturn = "@S\r\n\r\n\r\n#@\r\n#S";
    for (const std::string& text : {lf, crlf, noFinalNewline, extraBlankLines, crlfBlankOnlyCarriageReturn}) {
        const std::vector<Region> regions = day10::parseRegions(text);
        CHECK(regions.size() == 2);
        CHECK(rowsOf(regions[0]) == (std::vector<std::string>{"@S"}));
        CHECK(rowsOf(regions[1]) == (std::vector<std::string>{"#@", "#S"}));
        CHECK(day10::part1(regions) == 1);
    }
    CHECK(day10::parseRegions(extraBlankLines)[1].firstLine == 7);

    std::istringstream stream(crlf);
    CHECK(day10::part1(day10::parseRegions(stream)) == 1);

    // Empty input.
    CHECK_THROWS(std::invalid_argument, day10::parseRegions(""));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("\n\n\r\n"));
    std::istringstream empty;
    CHECK_THROWS(std::invalid_argument, day10::parseRegions(empty));

    // Malformed characters, including whitespace (a line of spaces is not blank) and lowercase.
    const std::string bad = messageOf<std::invalid_argument>([] { day10::parseRegions("@S\n\n@.x.S\n"); });
    CHECK(contains(bad, "line 3: column 3: unexpected character 'x'"));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("@ S"));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("@S\n  \n@S\n"));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("@s"));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("@S\t"));
    CHECK(contains(messageOf<std::invalid_argument>([] { day10::parseRegions(std::string("@\0S", 3)); }),
                   "character with code 0"));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("@S\r\r\n")); // a stray carriage return

    // Ragged rows.
    const std::string ragged = messageOf<std::invalid_argument>([] { day10::parseRegions("###\n#@S#\n###\n"); });
    CHECK(contains(ragged, "line 2: row has 4 tiles, expected 3"));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("@S\n@\n"));
    CHECK_THROWS(std::invalid_argument, day10::parseRegions("@S\n\n@S.\n@S\n"));
    // Rows of different lengths are fine in different regions.
    CHECK(day10::parseRegions("@S\n\n@.S\n").size() == 2);

    // A hand-built region whose tile count does not match its dimensions.
    Region broken;
    broken.height = 2;
    broken.width = 2;
    broken.tiles = {Tile::robot, Tile::shelter};
    CHECK_THROWS(std::invalid_argument, day10::buildGraph(broken));
}

void testArithmetic() {
    CHECK(day10::checkedAdd(uint64Max - 1, 1) == uint64Max);
    CHECK_THROWS(std::overflow_error, day10::checkedAdd(uint64Max, 1));
    CHECK(day10::checkedMultiply(0, uint64Max) == 0);
    CHECK(day10::checkedMultiply(uint64Max, 1) == uint64Max);
    CHECK_THROWS(std::overflow_error, day10::checkedMultiply(1ull << 32, 1ull << 32));

    const std::vector<std::uint32_t> distances(5, std::numeric_limits<std::uint32_t>::max());
    CHECK(day10::sum(distances) == 5 * static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max()));
    CHECK(day10::product(std::vector<std::uint64_t>{}) == 1);
    CHECK(day10::product(std::vector<std::uint64_t>{1ull << 31, 1ull << 31, 3}) == 3ull << 62);
    CHECK_THROWS(std::overflow_error, day10::product(std::vector<std::uint64_t>{1ull << 31, 1ull << 31, 4}));
    CHECK(day10::product(std::vector<std::uint64_t>{28, 0, uint64Max}) == 0);

    // End to end: five corridors of 9002 tiles need 9001 instructions each; 9001^4 fits, 9001^5 does not.
    const std::string corridor = "@" + std::string(9000, '.') + "S\n";
    std::string four;
    for (int i = 0; i < 4; ++i) {
        four += corridor + "\n";
    }
    CHECK(day10::part1(day10::parseRegions(four)) == 81018001ull * 81018001ull);
    CHECK_THROWS(std::overflow_error, day10::part1(day10::parseRegions(four + corridor)));
}

void testGeneratedMazes() {
    std::mt19937 rng(20261210);
    std::size_t regions = 0;
    std::size_t robots = 0;
    std::size_t cyclic = 0;
    for (int trial = 0; trial < 400; ++trial) {
        const auto uniform = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(rng); };
        const int blocks = uniform(1, 6);
        const int openings = trial % 2 == 0 ? 0 : uniform(1, 8);
        const std::vector<std::string> rows =
            mazeRegion(rng, blocks, uniform(1, 8), uniform(1, 8), openings, trial % 3 == 0);
        const Region region = regionOf(rows);
        checkGraphInvariants(region);
        const ReferenceResult reference = referenceRegion(rows);
        std::uint64_t minimum = 0;
        const Outcome outcome = productionOutcome(region, minimum);
        CHECK(outcome == reference.outcome);
        if (outcome != Outcome::solved || reference.outcome != Outcome::solved) {
            continue; // e.g. every block left empty
        }
        CHECK(minimum == reference.minimum);
        const day10::RegionGraph graph = day10::buildGraph(region);
        const std::vector<std::uint32_t> distance = day10::shelterDistances(graph, region);
        const std::vector<std::uint32_t> perRobot = day10::robotDistances(graph, distance);
        CHECK(perRobot.size() == reference.distances.size());
        for (std::size_t i = 0; i < perRobot.size() && i < reference.distances.size(); ++i) {
            CHECK(perRobot[i] == static_cast<std::uint32_t>(reference.distances[i]));
        }
        ++regions;
        robots += perRobot.size();
        cyclic += openings > 0 ? 1 : 0;
    }
    CHECK(regions > 300);
    std::cout << "generated mazes: " << regions << " solved regions (" << cyclic << " with cycles), " << robots
              << " robots\n";
}

void testRandomGrids() {
    std::mt19937 rng(10122026);
    std::array<std::size_t, 3> counts{};
    std::size_t joint = 0;
    std::size_t sharedJoint = 0;
    std::size_t sharedDiffers = 0;
    for (int trial = 0; trial < 6000; ++trial) {
        const auto uniform = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(rng); };
        const int height = uniform(1, 6);
        const int width = uniform(1, 6);
        const std::vector<std::string> rows = randomGrid(rng, height, width, uniform(0, 50), uniform(2, 12), uniform(2, 12));
        const Region region = regionOf(rows);
        checkGraphInvariants(region);
        const ReferenceResult reference = referenceRegion(rows);
        std::uint64_t minimum = 0;
        const Outcome outcome = productionOutcome(region, minimum);
        CHECK(outcome == reference.outcome);
        ++counts[static_cast<std::size_t>(reference.outcome)];
        std::size_t totalRobots = 0;
        for (const std::string& row : rows) {
            totalRobots += static_cast<std::size_t>(std::count(row.begin(), row.end(), '@'));
        }
        const std::size_t tiles = static_cast<std::size_t>(height * width);
        const bool smallEnough = totalRobots >= 1 && totalRobots <= 3 &&
                                 (totalRobots == 1 || tiles <= (totalRobots == 2 ? 36u : 20u));
        if (outcome == Outcome::solved && reference.outcome == Outcome::solved) {
            CHECK(minimum == reference.minimum);
            if (smallEnough) { // the multi-robot search agrees: collisions and assignment never matter
                CHECK(jointMinimum(rows) == static_cast<long long>(minimum));
                ++joint;
            }
        } else if (outcome == Outcome::unreachable && smallEnough) {
            CHECK(jointMinimum(rows) == -1);
        } else if (outcome == Outcome::unsupported && smallEnough && totalRobots >= 2) {
            // Rejected layouts can still be solvable; the multi-robot minimum is at least the sum of each
            // robot's nearest-shelter distance, and sometimes more (which is why they are rejected).
            const long long true_minimum = jointMinimum(rows);
            if (true_minimum >= 0) {
                const Grid grid = gridOf(rows);
                long long lowerBound = 0;
                std::vector<int> nearest(tiles, infinity);
                for (std::size_t t = 0; t < tiles; ++t) {
                    if (rows[t / static_cast<std::size_t>(width)][t % static_cast<std::size_t>(width)] == 'S') {
                        const std::vector<int> d = referenceDistances(grid, static_cast<int>(t) / width,
                                                                      static_cast<int>(t) % width);
                        for (std::size_t u = 0; u < tiles; ++u) {
                            nearest[u] = std::min(nearest[u], d[u]);
                        }
                    }
                }
                for (std::size_t t = 0; t < tiles; ++t) {
                    if (rows[t / static_cast<std::size_t>(width)][t % static_cast<std::size_t>(width)] == '@') {
                        lowerBound += nearest[t];
                    }
                }
                CHECK(true_minimum >= lowerBound);
                ++sharedJoint;
                sharedDiffers += true_minimum > lowerBound ? 1 : 0;
            }
        }
    }
    CHECK(counts[0] > 300 && counts[1] > 300 && counts[2] > 300); // every outcome is exercised
    CHECK(joint > 300);
    std::cout << "random grids: " << counts[0] << " solved, " << counts[1] << " unreachable, " << counts[2]
              << " unsupported; " << joint << " solved grids confirmed by multi-robot search; " << sharedDiffers
              << " of " << sharedJoint << " solvable shared-area grids need more than the nearest-shelter sum\n";
}

// ==== Part 2: broadcast instructions ====
//
// The references below work on grid coordinates only: tiles are row-major indices into the original
// rows, and a command is applied by looking at the neighboring character. They never use the
// production transition tables, predecessor lists, state codes or databases.

constexpr std::string_view officialSequences[3] = {"RRRRDLLLLDDDDRRUURRDD", "DDRRRRDDLLDRDRRR",
                                                   "RRRLDLLDDDDRRDDRRRRUULLLUURRRRDDDD"};

int commandIndex(char command) {
    switch (command) {
    case 'U': return 0;
    case 'D': return 1;
    case 'L': return 2;
    case 'R': return 3;
    default: return -1;
    }
}

// One broadcast command on grid tiles: each robot moves unless the neighbor is a crystal or off the grid.
std::vector<int> gridStep(const Grid& grid, const std::vector<int>& tiles, int command) {
    std::vector<int> next = tiles;
    for (int& tile : next) {
        const int r = tile / grid.width + offsets[static_cast<std::size_t>(command)].first;
        const int c = tile % grid.width + offsets[static_cast<std::size_t>(command)].second;
        if (grid.open(r, c)) {
            tile = r * grid.width + c;
        }
    }
    return next;
}

std::vector<int> robotTiles(const std::vector<std::string>& rows) {
    std::vector<int> tiles;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            if (rows[r][c] == '@') {
                tiles.push_back(static_cast<int>(r * rows[r].size() + c));
            }
        }
    }
    return tiles;
}

bool allSheltered(const Grid& grid, const std::vector<int>& tiles) {
    return std::all_of(tiles.begin(), tiles.end(),
                       [&](int t) { return grid.rows[t / grid.width][t % grid.width] == 'S'; });
}

struct Replay {
    std::string error;        // empty when the sequence is a valid solution
    bool leftShelter = false; // some robot stood on a shelter and later moved off it
    int blockedMoves = 0;     // robot-commands that left a robot in place
};

// Independent simulator: replays commands on the original grid and checks every rule.
Replay replay(const std::vector<std::string>& rows, std::string_view commands) {
    const Grid grid = gridOf(rows);
    std::vector<int> tiles = robotTiles(rows);
    Replay result;
    for (const char command : commands) {
        const int d = commandIndex(command);
        if (d < 0) {
            result.error = std::string("invalid command '") + command + "'";
            return result;
        }
        const std::vector<int> next = gridStep(grid, tiles, d);
        for (std::size_t i = 0; i < tiles.size(); ++i) {
            const int t = next[i];
            if (t < 0 || t >= grid.height * grid.width || grid.rows[t / grid.width][t % grid.width] == '#') {
                result.error = "a robot entered a crystal or left the region";
                return result;
            }
            const int dr = t / grid.width - tiles[i] / grid.width;
            const int dc = t % grid.width - tiles[i] % grid.width;
            if (std::abs(dr) + std::abs(dc) > 1) {
                result.error = "a robot moved more than one tile";
                return result;
            }
            result.blockedMoves += t == tiles[i] ? 1 : 0;
            const bool wasSheltered = grid.rows[tiles[i] / grid.width][tiles[i] % grid.width] == 'S';
            result.leftShelter = result.leftShelter || (wasSheltered && t != tiles[i]);
        }
        std::vector<int> sorted = next;
        std::sort(sorted.begin(), sorted.end());
        if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) {
            result.error = "two robots share a tile";
            return result;
        }
        tiles = next;
    }
    if (!allSheltered(grid, tiles)) {
        result.error = "not every robot ends in a shelter";
    }
    return result;
}

// Plain breadth-first search over explicit tuples of grid tiles; -1 if the goal is unreachable, -2 if
// more than `limit` states would be needed.
long long broadcastBfs(const std::vector<std::string>& rows, std::size_t limit = 400'000) {
    const Grid grid = gridOf(rows);
    const std::vector<int> start = robotTiles(rows);
    std::map<std::vector<int>, long long> distance{{start, 0}};
    std::vector<std::vector<int>> queue{start};
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const std::vector<int> state = queue[head];
        if (allSheltered(grid, state)) {
            return distance[state];
        }
        for (int d = 0; d < 4; ++d) {
            std::vector<int> next = gridStep(grid, state, d);
            if (distance.emplace(next, distance[state] + 1).second) {
                if (distance.size() > limit) {
                    return -2;
                }
                queue.push_back(std::move(next));
            }
        }
    }
    return -1;
}

// Exact distance to the goal of every tuple of the given robots (grid tiles of their components),
// by repeated relaxation d(s) = min over commands of 1 + d(step(s)) until nothing changes.
struct ExactTable {
    std::vector<std::vector<int>> componentTiles; // per chosen robot, its component's tiles
    std::vector<int> distance;                    // mixed radix over componentTiles (first robot fastest)

    std::size_t index(const std::vector<int>& tiles) const {
        std::size_t code = 0;
        for (std::size_t i = componentTiles.size(); i-- > 0;) {
            const auto& list = componentTiles[i];
            code = code * list.size() +
                   static_cast<std::size_t>(std::lower_bound(list.begin(), list.end(), tiles[i]) - list.begin());
        }
        return code;
    }
    std::vector<int> tuple(std::size_t code) const {
        std::vector<int> tiles;
        for (const auto& list : componentTiles) {
            tiles.push_back(list[code % list.size()]);
            code /= list.size();
        }
        return tiles;
    }
};

std::vector<int> componentOf(const Grid& grid, int tile) {
    const std::vector<int> label = referenceLabels(grid);
    std::vector<int> tiles;
    for (int t = 0; t < grid.height * grid.width; ++t) {
        if (label[t] >= 0 && label[t] == label[tile]) {
            tiles.push_back(t);
        }
    }
    return tiles;
}

int shelterOf(const Grid& grid, int tile) {
    for (const int t : componentOf(grid, tile)) {
        if (grid.rows[t / grid.width][t % grid.width] == 'S') {
            return t;
        }
    }
    return -1;
}

ExactTable exactTable(const std::vector<std::string>& rows, const std::vector<int>& robots) {
    const Grid grid = gridOf(rows);
    ExactTable table;
    std::vector<int> goal;
    std::size_t states = 1;
    for (const int robot : robots) {
        table.componentTiles.push_back(componentOf(grid, robot));
        states *= table.componentTiles.back().size();
        goal.push_back(shelterOf(grid, robot));
    }
    table.distance.assign(states, infinity);
    table.distance[table.index(goal)] = 0;
    for (bool changed = true; changed;) {
        changed = false;
        for (std::size_t code = 0; code < states; ++code) {
            const std::vector<int> tiles = table.tuple(code);
            for (int d = 0; d < 4; ++d) {
                const int via = table.distance[table.index(gridStep(grid, tiles, d))] + 1;
                if (via < table.distance[code]) {
                    table.distance[code] = via;
                    changed = true;
                }
            }
        }
    }
    return table;
}

// Production agent a's robot tile and the local position of a grid tile in agent a's component.
int agentRobotTile(const day10::Broadcast& broadcast, std::size_t a) {
    const day10::Agent& agent = broadcast.agents()[a];
    return static_cast<int>(broadcast.graph().tileOf[agent.first + agent.start]);
}

std::uint32_t localPosition(const day10::Broadcast& broadcast, std::size_t a, int tile) {
    const day10::Agent& agent = broadcast.agents()[a];
    for (std::uint32_t p = 0; p < agent.size; ++p) {
        if (static_cast<int>(broadcast.graph().tileOf[agent.first + p]) == tile) {
            return p;
        }
    }
    throw std::logic_error("tile outside the agent's component");
}

std::uint32_t exactOrUnreachable(int distance) {
    return distance >= infinity ? day10::unreachable : static_cast<std::uint32_t>(distance);
}

// Every predecessor list inverts its direction, and the lists partition each component.
void checkPredecessors(const day10::Broadcast& broadcast) {
    for (std::size_t a = 0; a < broadcast.agents().size(); ++a) {
        const std::uint32_t size = broadcast.agents()[a].size;
        for (std::size_t d = 0; d < 4; ++d) {
            std::size_t total = 0;
            for (std::uint32_t p = 0; p < size; ++p) {
                const auto list = broadcast.predecessors(a, p, d);
                total += list.size();
                for (const std::uint32_t q : list) {
                    CHECK(broadcast.move(a, q, d) == p);
                }
                for (std::uint32_t q = 0; q < size; ++q) {
                    if (broadcast.move(a, q, d) == p) {
                        CHECK(std::find(list.begin(), list.end(), q) != list.end());
                    }
                }
            }
            CHECK(total == size);
        }
    }
}

// Production pair tables equal independently relaxed pair distances; the heuristic is admissible and
// consistent on every full state, and the sum of pair distances is not admissible somewhere (returns
// whether such a state was seen).
bool checkDatabasesExhaustively(const std::vector<std::string>& rows) {
    const day10::Broadcast broadcast(regionOf(rows));
    const std::size_t robots = broadcast.agents().size();
    std::vector<int> robotTile;
    for (std::size_t a = 0; a < robots; ++a) {
        robotTile.push_back(agentRobotTile(broadcast, a));
    }
    const day10::PairHeuristic heuristic(broadcast);
    CHECK(heuristic.databases().size() == robots * (robots - 1) / 2);
    for (const day10::PairDatabase& database : heuristic.databases()) {
        const ExactTable pair = exactTable(rows, {robotTile[database.first()], robotTile[database.second()]});
        std::size_t reachable = 0;
        for (std::size_t code = 0; code < pair.distance.size(); ++code) {
            const std::vector<int> tiles = pair.tuple(code);
            const std::uint32_t expected = exactOrUnreachable(pair.distance[code]);
            reachable += expected != day10::unreachable ? 1 : 0;
            CHECK(database.distance(localPosition(broadcast, database.first(), tiles[0]),
                                    localPosition(broadcast, database.second(), tiles[1])) == expected);
        }
        CHECK(database.reachable() == reachable);
        CHECK(database.entries() == pair.distance.size());
    }

    const ExactTable full = exactTable(rows, robotTile);
    const Grid grid = gridOf(rows);
    bool sumOverestimates = false;
    const auto local = [&](const std::vector<int>& tiles) {
        std::vector<std::uint32_t> positions;
        for (std::size_t a = 0; a < robots; ++a) {
            positions.push_back(localPosition(broadcast, a, tiles[a]));
        }
        return positions;
    };
    for (std::size_t code = 0; code < full.distance.size(); ++code) {
        const std::vector<int> tiles = full.tuple(code);
        const std::vector<std::uint32_t> positions = local(tiles);
        const std::uint32_t h = heuristic(positions);
        const std::uint32_t exact = exactOrUnreachable(full.distance[code]);
        CHECK(h <= exact); // admissible; an unreachable h implies an unreachable state
        CHECK((h == 0) == (exact == 0)); // zero exactly at the goal
        std::uint64_t pairSum = 0;
        bool anyUnreachable = false;
        for (const day10::PairDatabase& database : heuristic.databases()) {
            const std::uint32_t d = database.distance(positions[database.first()], positions[database.second()]);
            anyUnreachable = anyUnreachable || d == day10::unreachable;
            pairSum += d;
        }
        sumOverestimates = sumOverestimates || (!anyUnreachable && exact != day10::unreachable && pairSum > exact);
        for (int d = 0; d < 4; ++d) {
            const std::uint32_t next = heuristic(local(gridStep(grid, tiles, d)));
            if (h == day10::unreachable) {
                CHECK(next == day10::unreachable); // dead states only lead to dead states
            } else if (next != day10::unreachable) {
                CHECK(h <= next + 1); // consistent
            }
        }
    }
    return sumOverestimates;
}

enum class Compared { solved, unreachable, skipped };

// Solves with production and checks the answer against plain BFS and the command sequence by replay.
Compared checkAgainstBfs(const std::vector<std::string>& rows, std::size_t& leftShelter) {
    const long long expected = broadcastBfs(rows);
    if (expected == -2) {
        return Compared::skipped; // too large for the plain reference
    }
    const Region region = regionOf(rows);
    if (expected == -1) {
        CHECK_THROWS(Unreachable, day10::solveBroadcast(region));
        return Compared::unreachable;
    }
    const day10::BroadcastSolution solution = day10::solveBroadcast(region);
    CHECK(solution.instructions == static_cast<std::uint64_t>(expected));
    CHECK(solution.commands.size() == solution.instructions);
    const Replay result = replay(rows, solution.commands);
    CHECK(result.error.empty());
    leftShelter += result.leftShelter ? 1 : 0;

    const day10::Broadcast broadcast(region);
    if (broadcast.agents().size() >= 2) { // any subset of pairs, including none (h = 0), stays exact
        const std::pair<std::size_t, std::size_t> first{0, 1};
        const day10::BroadcastSolution partial =
            day10::searchBroadcast(broadcast, day10::PairHeuristic(broadcast, std::span(&first, 1)));
        CHECK(partial.instructions == static_cast<std::uint64_t>(expected));
        CHECK(replay(rows, partial.commands).error.empty());
        const day10::BroadcastSolution blind =
            day10::searchBroadcast(broadcast, day10::PairHeuristic(broadcast, {}));
        CHECK(blind.instructions == static_cast<std::uint64_t>(expected));
    }
    return Compared::solved;
}

void testPart2Example() {
    const std::vector<Region> regions = day10::parseRegions(example);
    CHECK((day10::broadcastMinima(regions) == std::vector<std::uint64_t>{21, 16, 34}));
    CHECK(day10::part2(regions) == 11424);
    CHECK(day10::part1(regions) == 48384); // Part 1 is unchanged

    for (std::size_t i = 0; i < regions.size(); ++i) {
        const std::vector<std::string> rows = rowsOf(regions[i]);
        // The official sequences are valid and as long as the minimum.
        const Replay official = replay(rows, officialSequences[i]);
        CHECK(official.error.empty());
        CHECK(broadcastBfs(rows) == static_cast<long long>(officialSequences[i].size()));
        // Production's own sequence is valid too, and has exactly the reported length.
        const day10::BroadcastSolution solution = day10::solveBroadcast(regions[i], i + 1);
        CHECK(solution.method == day10::Method::search);
        CHECK(solution.commands.size() == solution.instructions);
        CHECK(replay(rows, solution.commands).error.empty());
        const std::size_t robots = day10::Broadcast(regions[i]).agents().size();
        CHECK(solution.stats.databases == robots * (robots - 1) / 2);
        CHECK(solution.stats.initialHeuristic <= solution.instructions);
        CHECK(solution.stats.expanded > 0 && solution.stats.discovered >= solution.stats.expanded);
        // One command shorter is not enough.
        CHECK(!replay(rows, officialSequences[i].substr(1)).error.empty());
    }
    // Region 1 of the example: exhaustive pair-table, admissibility and consistency checks (17^3 states).
    CHECK(checkDatabasesExhaustively(rowsOf(regions[0])));
}

void testBroadcastRules() {
    // The simulator itself: invalid letters, blocked robots, crystals and the final condition.
    CHECK(replay({"@S"}, "R").error.empty());
    CHECK(replay({"@S"}, "X").error == "invalid command 'X'");
    CHECK(replay({"@S"}, "").error == "not every robot ends in a shelter");
    CHECK(replay({"@S"}, "RR").error.empty() && replay({"@S"}, "RR").blockedMoves == 1);
    CHECK(replay({"@S"}, "RL").error == "not every robot ends in a shelter");
    CHECK(replay({"@S"}, "RLR").leftShelter);

    // One robot: its Part 1 shortest-path distance, without a search.
    const day10::BroadcastSolution one = day10::solveBroadcast(day10::parseRegions("#####\n#@#S#\n#...#\n#####").front());
    CHECK(one.method == day10::Method::single && one.instructions == 4 && one.commands == "DRRU");
    CHECK(day10::solveBroadcast(day10::parseRegions("@......S").front()).instructions == 7);

    // Two robots: the pair database's start distance, without A*.
    const day10::BroadcastSolution two = day10::solveBroadcast(day10::parseRegions("@.S#@..S").front());
    CHECK(two.method == day10::Method::pair && two.instructions == 3 && two.commands == "RRR");
    CHECK(two.stats.databases == 1 && two.stats.databaseEntries == 12 && two.stats.expanded == 0);
    CHECK(replay({"@.S#@..S"}, "RRR").blockedMoves == 1); // the first robot is blocked on its shelter

    // Identical layouts move in lockstep: two equal components cost as much as one.
    CHECK(day10::solveBroadcast(day10::parseRegions("@.S#@.S").front()).instructions == 2);
    CHECK(day10::solveBroadcast(day10::parseRegions("@.S#@.S#@.S#@.S").front()).instructions == 2);
    CHECK(day10::solveBroadcast(day10::parseRegions("@.S#@.S#@.S#@.S").front()).method == day10::Method::search);

    // Each shelter is individually reachable, but never both at once: the first robot is always at most
    // as far right as the second (both clamp to [0, 2] within their corridors).
    CHECK(day10::regionMinimum(day10::parseRegions("@.S#S.@").front()) == 4);
    CHECK(broadcastBfs({"@.S#S.@"}) == -1);
    const std::string unreachableMessage =
        messageOf<Unreachable>([] { day10::solveBroadcast(day10::parseRegions("@.S#S.@").front()); });
    CHECK(contains(unreachableMessage, "region 1 (line 1): no broadcast sequence brings every robot"));
    CHECK_THROWS(Unreachable, day10::solveBroadcast(day10::parseRegions("@.S#S.@#@.S").front()));
    CHECK_THROWS(Unreachable, day10::part2(day10::parseRegions("@S\n\n@.S#S.@\n")));
    // Part 2 keeps Part 1's supported domain.
    CHECK_THROWS(UnsupportedLayout, day10::solveBroadcast(day10::parseRegions("@@SS").front()));
    CHECK_THROWS(Unreachable, day10::solveBroadcast(day10::parseRegions("@#S").front()));

    // The first robot reaches its shelter after one R, has to leave it with the second R (the second
    // robot needs two), and returns with the final L, which the second robot ignores (crystal).
    const std::vector<std::string> leave{"@S.#@..", "######.", "######S"};
    CHECK(broadcastBfs(leave) == 5);
    const day10::BroadcastSolution leaving = day10::solveBroadcast(regionOf(leave));
    CHECK(leaving.instructions == 5);
    CHECK(replay(leave, "RRDDL").error.empty() && replay(leave, "RRDDL").leftShelter);
    CHECK(replay(leave, leaving.commands).error.empty() && replay(leave, leaving.commands).leftShelter);
    CHECK(!replay(leave, "RRDD").error.empty());

    // On the same region: the first robot has local positions 0, 1 (shelter), 2 along its row; the
    // second has 0, 1, 2 along its row and then 3, 4 (shelter) down the last column.
    const day10::Broadcast broadcast(regionOf(leave));
    CHECK(broadcast.agents().size() == 2);
    CHECK(broadcast.agents()[0].start == 0 && broadcast.agents()[0].goal == 1);
    CHECK(broadcast.agents()[1].start == 0 && broadcast.agents()[1].goal == 4);
    CHECK(broadcast.agents()[0].size == 3 && broadcast.agents()[1].size == 5);

    // A command that moves nobody is a self-loop for the whole state.
    std::vector<std::uint32_t> next(2);
    CHECK(!broadcast.step(std::vector<std::uint32_t>{0, 0}, day10::up, next));
    CHECK(next == (std::vector<std::uint32_t>{0, 0}));
    CHECK(broadcast.step(std::vector<std::uint32_t>{2, 0}, day10::right, next)); // only the second moves
    CHECK(next == (std::vector<std::uint32_t>{2, 1}));
    CHECK(!broadcast.step(std::vector<std::uint32_t>{2, 4}, day10::right, next));
    CHECK(!broadcast.step(std::vector<std::uint32_t>{0, 3}, day10::left, next));

    // Multiple predecessors: right leads to the row's end from itself (blocked) and from the middle;
    // nothing leads right to the first tile; left leads to it from itself and from the middle; the first
    // robot cannot move vertically, so up leads to each position only from itself.
    const auto list = [&](std::size_t a, std::uint32_t p, std::size_t d) {
        const auto span = broadcast.predecessors(a, p, d);
        return std::vector<std::uint32_t>(span.begin(), span.end());
    };
    CHECK((list(0, 2, day10::right) == std::vector<std::uint32_t>{1, 2}));
    CHECK(list(0, 0, day10::right).empty());
    CHECK((list(0, 0, day10::left) == std::vector<std::uint32_t>{0, 1}));
    for (std::uint32_t p = 0; p < 3; ++p) {
        CHECK(list(0, p, day10::up) == std::vector<std::uint32_t>{p});
    }
    // The second robot: down reaches 4 from 3 and 4, up reaches 2 from 2 (the top row is blocked above)
    // and from 3, and down reaches 0 only from 0 itself.
    CHECK((list(1, 4, day10::down) == std::vector<std::uint32_t>{3, 4}));
    CHECK((list(1, 2, day10::up) == std::vector<std::uint32_t>{2, 3}));
    CHECK((list(1, 0, day10::down) == std::vector<std::uint32_t>{0}));
    checkPredecessors(broadcast);
    // The opposite direction is not an inverse: left takes the end of the row to the middle, but right
    // reaches the end from both the middle and the end itself.
    CHECK(broadcast.move(0, 2, day10::left) == 1 && list(0, 2, day10::right).size() == 2);

    // Exact pair distances, by hand: (first, second) local positions.
    const day10::PairDatabase pair(broadcast, 0, 1);
    CHECK(pair.entries() == 15);
    CHECK(pair.distance(1, 4) == 0);
    CHECK(pair.distance(2, 4) == 1 && pair.distance(1, 3) == 1 && pair.distance(0, 4) == 1);
    CHECK(pair.distance(2, 3) == 2);
    CHECK(pair.distance(0, 0) == 5 && pair.distance(1, 0) == 5);
    checkDatabasesExhaustively(leave); // the whole table against independent relaxation
}

void testStateCodec() {
    const auto agents = [](std::vector<std::uint32_t> sizes) {
        std::vector<day10::Agent> result;
        for (const std::uint32_t size : sizes) {
            day10::Agent agent;
            agent.size = size;
            result.push_back(agent);
        }
        return result;
    };
    const day10::StateCodec twelve(agents(std::vector<std::uint32_t>(12, 17)));
    std::uint64_t states = 1;
    for (int i = 0; i < 12; ++i) {
        states *= 17;
    }
    CHECK(twelve.states() == states && twelve.bits() == 50); // 17^12 is about 2^49.05
    const std::vector<std::uint32_t> last(12, 16);
    CHECK(twelve.encode(last) == states - 1);
    std::vector<std::uint32_t> decoded(12);
    twelve.decode(states - 1, decoded);
    CHECK(decoded == last);
    CHECK_THROWS(std::out_of_range, twelve.decode(states, decoded));
    std::vector<std::uint32_t> outside(12, 0);
    outside[5] = 17;
    CHECK_THROWS(std::out_of_range, twelve.encode(outside));

    // Mixed sizes: the first agent varies fastest; every code round-trips.
    const day10::StateCodec mixed(agents({3, 1, 5, 2}));
    CHECK(mixed.states() == 30 && mixed.bits() == 5);
    CHECK(mixed.encode(std::vector<std::uint32_t>{1, 0, 0, 0}) == 1);
    CHECK(mixed.encode(std::vector<std::uint32_t>{0, 0, 1, 0}) == 3);
    CHECK(mixed.encode(std::vector<std::uint32_t>{0, 0, 0, 1}) == 15);
    std::vector<std::uint32_t> positions(4);
    for (std::uint64_t code = 0; code < 30; ++code) {
        mixed.decode(code, positions);
        CHECK(mixed.encode(positions) == code);
    }
    CHECK(day10::StateCodec(agents({1})).bits() == 0);

    // The 64-bit boundary: 2^48 * 65535 states fit (codes up to 2^64 - 2^48 - 1), 2^64 does not.
    const day10::StateCodec widest(agents({65536, 65536, 65536, 65535}));
    CHECK(widest.states() == (std::uint64_t{65535} << 48) && widest.bits() == 64);
    CHECK(widest.encode(std::vector<std::uint32_t>{65535, 65535, 65535, 65534}) == widest.states() - 1);
    widest.decode(widest.states() - 1, positions);
    CHECK(positions == (std::vector<std::uint32_t>{65535, 65535, 65535, 65534}));
    CHECK_THROWS(UnsupportedLayout, day10::StateCodec(agents({65536, 65536, 65536, 65536})));
    CHECK_THROWS(UnsupportedLayout, day10::StateCodec(agents(std::vector<std::uint32_t>(64, 3))));
    CHECK_THROWS(std::invalid_argument, day10::StateCodec(agents({4, 0})));
}

void testPart2Arithmetic() {
    // Pair databases are dense, so their size is checked before allocating: 16385^2 > 2^28 entries.
    const std::string longCorridor = "@" + std::string(16383, '.') + "S";
    const std::string twoCorridors = longCorridor + "\n" + std::string(16385, '#') + "\n" + longCorridor + "\n";
    CHECK_THROWS(std::length_error, day10::solveBroadcast(day10::parseRegions(twoCorridors).front()));
    CHECK_THROWS(std::invalid_argument, day10::PairDatabase(day10::Broadcast(regionOf({"@S#@S"})), 0, 0));
    CHECK_THROWS(std::invalid_argument, day10::PairDatabase(day10::Broadcast(regionOf({"@S#@S"})), 0, 2));

    // The product of the regional minima is checked: 9001^4 fits, 9001^5 does not.
    const std::string corridor = "@" + std::string(9000, '.') + "S\n";
    std::string four;
    for (int i = 0; i < 4; ++i) {
        four += corridor + "\n";
    }
    CHECK(day10::part2(day10::parseRegions(four)) == 81018001ull * 81018001ull);
    CHECK_THROWS(std::overflow_error, day10::part2(day10::parseRegions(four + corridor)));
    CHECK(day10::part2(day10::parseRegions("@S\n\n@..S\n\n@.S#@..S")) == 1 * 3 * 3);
}

void testPart2Generated() {
    std::mt19937 rng(10122026);
    std::size_t compared = 0;
    std::size_t leftShelter = 0;
    std::size_t searched = 0;
    std::size_t unreachableGoals = 0;
    const auto uniform = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(rng); };
    // Deterministic mazes with up to four robots in small components (some identical, some cyclic).
    for (int trial = 0; trial < 700; ++trial) {
        const std::vector<std::string> rows =
            mazeRegion(rng, uniform(2, 4), uniform(1, 3), uniform(1, 3), trial % 2 == 0 ? 0 : uniform(1, 3), false);
        const ReferenceResult reference = referenceRegion(rows);
        if (reference.outcome != Outcome::solved) {
            continue;
        }
        checkPredecessors(day10::Broadcast(regionOf(rows)));
        const Compared outcome = checkAgainstBfs(rows, leftShelter);
        compared += outcome == Compared::solved ? 1 : 0;
        unreachableGoals += outcome == Compared::unreachable ? 1 : 0;
        searched += outcome == Compared::solved && reference.distances.size() >= 3 ? 1 : 0;
    }
    // Random small groups on irregular grids.
    for (int trial = 0; trial < 5000; ++trial) {
        const std::vector<std::string> rows =
            randomGrid(rng, uniform(1, 5), uniform(2, 6), uniform(15, 45), uniform(3, 10), uniform(3, 10));
        if (referenceRegion(rows).outcome != Outcome::solved) {
            continue;
        }
        const Compared outcome = checkAgainstBfs(rows, leftShelter);
        compared += outcome == Compared::solved ? 1 : 0;
        unreachableGoals += outcome == Compared::unreachable ? 1 : 0;
    }
    // Exhaustive pair-table, admissibility and consistency checks on small three-robot mazes.
    std::size_t exhaustive = 0;
    std::size_t sumOverestimates = 0;
    for (int trial = 0; exhaustive < 12 && trial < 200; ++trial) {
        const std::vector<std::string> rows = mazeRegion(rng, 3, uniform(1, 2), uniform(1, 3), uniform(0, 2), false);
        const ReferenceResult reference = referenceRegion(rows);
        if (reference.outcome != Outcome::solved || reference.distances.size() < 3) {
            continue;
        }
        sumOverestimates += checkDatabasesExhaustively(rows) ? 1 : 0;
        ++exhaustive;
    }
    CHECK(compared > 500 && searched > 50 && leftShelter > 0 && unreachableGoals > 0 && exhaustive == 12);
    CHECK(sumOverestimates > 0); // summing overlapping pair distances overestimates somewhere
    std::cout << "broadcast: " << compared << " solved instances match plain BFS (" << searched
              << " mazes with 3+ robots), " << unreachableGoals << " unreachable joint goals, " << leftShelter
              << " optimal sequences leave a shelter; " << exhaustive << " exhaustive heuristic checks ("
              << sumOverestimates << " where the pair sum overestimates)\n";
}

} // namespace

int main() {
    try {
        testExample();
        testSmallRegions();
        testUnsupportedLayouts();
        testGraph();
        testParsing();
        testArithmetic();
        testGeneratedMazes();
        testRandomGrids();
        testPart2Example();
        testBroadcastRules();
        testStateCodec();
        testPart2Arithmetic();
        testPart2Generated();
    } catch (const std::exception& error) {
        std::cerr << "FAILED: unexpected exception: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day10 tests passed\n";
    return EXIT_SUCCESS;
}
