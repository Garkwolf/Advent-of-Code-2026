#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <limits>
#include <queue>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace day10 {

// ---- Regions ----

enum class Tile : std::uint8_t { crystal, path, robot, shelter };

constexpr bool walkable(Tile tile) { return tile != Tile::crystal; }

struct Region {
    std::size_t height = 0;
    std::size_t width = 0;
    std::vector<Tile> tiles; // row-major, height * width
    std::size_t firstLine = 0; // 1-based input line of the region's first row (for error messages)
};

namespace detail {

// Error messages are built only on failure paths (std::to_string is not constexpr).
[[noreturn]] inline void fail(std::size_t lineNumber, const std::string& message) {
    throw std::invalid_argument("line " + std::to_string(lineNumber) + ": " + message);
}

[[noreturn]] inline void failCharacter(std::size_t lineNumber, std::size_t column, char symbol) {
    const auto code = static_cast<unsigned char>(symbol);
    fail(lineNumber, "column " + std::to_string(column) + ": unexpected character " +
                         (code >= 0x20 && code < 0x7F ? "'" + std::string(1, symbol) + "'"
                                                      : "with code " + std::to_string(code)));
}

[[noreturn]] inline void failRaggedRow(std::size_t lineNumber, std::size_t length, std::size_t expected) {
    fail(lineNumber, "row has " + std::to_string(length) + " tiles, expected " + std::to_string(expected));
}

constexpr Tile tileFromSymbol(char symbol, std::size_t lineNumber, std::size_t column) {
    switch (symbol) {
    case '#': return Tile::crystal;
    case '.': return Tile::path;
    case '@': return Tile::robot;
    case 'S': return Tile::shelter;
    default: failCharacter(lineNumber, column, symbol);
    }
}

} // namespace detail

// One region per block of consecutive non-blank lines; blocks are separated by one or more blank lines
// (blank lines before the first and after the last region are ignored). LF or CRLF, final newline
// optional. Every row of a region has the same length and uses only '#', '.', '@' and 'S'.
// Different regions may have different dimensions.
constexpr std::vector<Region> parseRegions(std::string_view text) {
    std::vector<Region> regions;
    bool inRegion = false;
    std::size_t lineNumber = 0;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (line.empty()) {
            inRegion = false;
            continue;
        }
        if (!inRegion) {
            regions.emplace_back();
            regions.back().width = line.size();
            regions.back().firstLine = lineNumber;
            inRegion = true;
        }
        Region& region = regions.back();
        if (line.size() != region.width) {
            detail::failRaggedRow(lineNumber, line.size(), region.width);
        }
        for (std::size_t column = 0; column < line.size(); ++column) {
            region.tiles.push_back(detail::tileFromSymbol(line[column], lineNumber, column + 1));
        }
        ++region.height;
    }
    if (regions.empty()) {
        throw std::invalid_argument("empty input: no regions");
    }
    return regions;
}

inline std::vector<Region> parseRegions(std::istream& input) {
    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (input.bad()) {
        throw std::runtime_error("cannot read the input");
    }
    return parseRegions(std::string_view(text));
}

// ---- Graph ----
//
// Every walkable tile is a vertex. Vertices are numbered in breadth-first discovery order, so each
// connected component occupies one contiguous index range and starts at its first tile in row-major
// order. next[v][d] is the vertex one instruction in direction d leads to; a move into a crystal or
// off the region leaves the robot where it is, so it is stored as v itself (a self-loop).

enum Direction : std::uint8_t { up, down, left, right };

inline constexpr std::uint32_t noVertex = std::numeric_limits<std::uint32_t>::max();

struct Component {
    std::uint32_t first = 0;          // first vertex index
    std::uint32_t size = 0;           // number of walkable tiles
    std::uint32_t robots = 0;         // number of robots
    std::uint32_t shelters = 0;       // number of shelters
    std::uint32_t robot = noVertex;   // a robot's vertex (the first one discovered), if any
    std::uint32_t shelter = noVertex; // a shelter's vertex (the first one discovered), if any
};

struct RegionGraph {
    std::size_t height = 0;
    std::size_t width = 0;
    std::vector<std::uint32_t> tileOf;              // vertex -> row-major tile index
    std::vector<std::array<std::uint32_t, 4>> next; // vertex -> neighbor per Direction (itself if blocked)
    std::vector<Component> components;              // in discovery order
};

// Breadth-first search from every walkable tile not yet reached discovers the components and their
// transitions. The vertex array doubles as the queue: the vertices of a component are exactly the
// tiles appended to it while that component is being searched.
constexpr RegionGraph buildGraph(const Region& region) {
    if (region.height == 0 || region.width == 0 ||
        region.width > std::numeric_limits<std::size_t>::max() / region.height ||
        region.tiles.size() != region.height * region.width) {
        throw std::invalid_argument("the tile count does not match the region dimensions");
    }
    if (region.tiles.size() >= noVertex) {
        throw std::length_error("the region has too many tiles for 32-bit vertex indices");
    }

    RegionGraph graph;
    graph.height = region.height;
    graph.width = region.width;
    std::vector<std::uint32_t> vertexOf(region.tiles.size(), noVertex);

    // The tile reached from `tile` in direction d, or `tile` itself if that move is blocked.
    const auto step = [&](std::size_t tile, std::size_t d) {
        const std::size_t row = tile / region.width;
        const std::size_t column = tile % region.width;
        std::size_t target = tile;
        switch (d) {
        case up: target = row > 0 ? tile - region.width : tile; break;
        case down: target = row + 1 < region.height ? tile + region.width : tile; break;
        case left: target = column > 0 ? tile - 1 : tile; break;
        default: target = column + 1 < region.width ? tile + 1 : tile; break;
        }
        return walkable(region.tiles[target]) ? target : tile;
    };
    const auto discover = [&](std::size_t tile) {
        vertexOf[tile] = static_cast<std::uint32_t>(graph.tileOf.size());
        graph.tileOf.push_back(static_cast<std::uint32_t>(tile));
    };

    for (std::size_t start = 0; start < region.tiles.size(); ++start) {
        if (!walkable(region.tiles[start]) || vertexOf[start] != noVertex) {
            continue;
        }
        Component component;
        component.first = static_cast<std::uint32_t>(graph.tileOf.size());
        discover(start);
        for (std::uint32_t v = component.first; v < graph.tileOf.size(); ++v) {
            const std::size_t tile = graph.tileOf[v];
            if (region.tiles[tile] == Tile::robot) {
                ++component.robots;
                component.robot = component.robot == noVertex ? v : component.robot;
            } else if (region.tiles[tile] == Tile::shelter) {
                ++component.shelters;
                component.shelter = component.shelter == noVertex ? v : component.shelter;
            }
            for (std::size_t d = 0; d < 4; ++d) {
                const std::size_t target = step(tile, d);
                if (vertexOf[target] == noVertex) {
                    discover(target);
                }
            }
        }
        component.size = static_cast<std::uint32_t>(graph.tileOf.size()) - component.first;
        graph.components.push_back(component);
    }

    // Every neighbor was discovered before its vertex was expanded, so all indices are known now.
    graph.next.resize(graph.tileOf.size());
    for (std::uint32_t v = 0; v < graph.tileOf.size(); ++v) {
        for (std::size_t d = 0; d < 4; ++d) {
            graph.next[v][d] = vertexOf[step(graph.tileOf[v], d)];
        }
    }
    return graph;
}

// ---- Supported domain ----
//
// Part 1 supports exactly the regions in which every robot is isolated: its component contains no
// other robot and exactly one shelter. Components without robots may contain anything (they can
// never be used). Under this contract the minimum is the sum of independent shortest-path distances:
//   * Lower bound: an instruction moves one robot one tile, so a robot that ends on a shelter received
//     at least as many instructions as its shortest path to the shelter it ends on. It can only reach
//     shelters in its own component, and there is exactly one, so the bound is that distance.
//   * Achievable: move the robots one after another along shortest paths. A path stays inside its
//     component, and no other robot is ever in that component, so no move enters an occupied tile.
//   * Distinct shelters: each shelter belongs to one component and each component to at most one
//     robot, so the forced assignment is one-to-one.
// Hence collisions and assignment never matter. Anything else is rejected instead of guessed: two
// robots sharing a component would need multi-agent search (they can block each other's corridors),
// and several shelters in a robot's component make the assignment a choice.

// A robot cannot reach any shelter: the region has no solution.
struct Unreachable : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The layout is valid but outside the isolated-component domain this solver supports.
struct UnsupportedLayout : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// "row R, column C" (1-based) of a vertex's tile.
inline std::string tileName(const RegionGraph& graph, std::uint32_t vertex) {
    const std::size_t tile = graph.tileOf[vertex];
    return "row " + std::to_string(tile / graph.width + 1) + ", column " + std::to_string(tile % graph.width + 1);
}

namespace detail {

inline std::string regionName(std::size_t number, std::size_t firstLine) {
    return "region " + std::to_string(number) + " (line " + std::to_string(firstLine) + ")";
}

[[noreturn]] inline void rejectComponent(const RegionGraph& graph, const Component& component, std::size_t number,
                                         std::size_t firstLine) {
    const std::string where = regionName(number, firstLine) + ": the robot at " + tileName(graph, component.robot);
    if (component.robots > 1) {
        throw UnsupportedLayout(where + " shares its connected area with " + std::to_string(component.robots - 1) +
                                " other robot(s); only isolated robots are supported");
    }
    if (component.shelters == 0) {
        throw Unreachable(where + " cannot reach any shelter");
    }
    throw UnsupportedLayout(where + " can reach " + std::to_string(component.shelters) +
                            " shelters; only one shelter per robot is supported");
}

[[noreturn]] inline void rejectNoRobots(std::size_t number, std::size_t firstLine) {
    throw UnsupportedLayout(regionName(number, firstLine) + " contains no robots");
}

} // namespace detail

// Throws unless the region has a robot and every robot is isolated in a component with exactly one
// shelter. `number` (1-based) and `firstLine` only label the error message.
constexpr void requireIsolatedRobots(const RegionGraph& graph, std::size_t number = 1, std::size_t firstLine = 1) {
    bool anyRobot = false;
    for (const Component& component : graph.components) {
        if (component.robots == 0) {
            continue;
        }
        anyRobot = true;
        if (component.robots != 1 || component.shelters != 1) {
            detail::rejectComponent(graph, component, number, firstLine);
        }
    }
    if (!anyRobot) {
        detail::rejectNoRobots(number, firstLine);
    }
}

// ---- Distances ----

inline constexpr std::uint32_t unreachable = std::numeric_limits<std::uint32_t>::max();

// Instructions from every vertex to the nearest shelter in its component (`unreachable` in components
// without one): one multi-source breadth-first search over the transitions, all shelters at distance 0.
// Self-loops never discover anything, so blocked moves need no special case.
constexpr std::vector<std::uint32_t> shelterDistances(const RegionGraph& graph, const Region& region) {
    std::vector<std::uint32_t> distance(graph.tileOf.size(), unreachable);
    std::vector<std::uint32_t> queue;
    queue.reserve(graph.tileOf.size());
    for (std::uint32_t v = 0; v < graph.tileOf.size(); ++v) {
        if (region.tiles[graph.tileOf[v]] == Tile::shelter) {
            distance[v] = 0;
            queue.push_back(v);
        }
    }
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const std::uint32_t v = queue[head];
        for (const std::uint32_t w : graph.next[v]) {
            if (distance[w] == unreachable) {
                distance[w] = distance[v] + 1;
                queue.push_back(w);
            }
        }
    }
    return distance;
}

// ---- Aggregation (checked uint64) ----

constexpr std::uint64_t checkedAdd(std::uint64_t a, std::uint64_t b) {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) {
        throw std::overflow_error("instruction count overflows 64 bits");
    }
    return a + b;
}

constexpr std::uint64_t checkedMultiply(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) {
        throw std::overflow_error("product of instruction counts overflows 64 bits");
    }
    return a * b;
}

// Per robot (in component order), its shortest distance to its shelter. Requires the isolated contract.
constexpr std::vector<std::uint32_t> robotDistances(const RegionGraph& graph, std::span<const std::uint32_t> distance) {
    std::vector<std::uint32_t> result;
    for (const Component& component : graph.components) {
        if (component.robots != 0) {
            result.push_back(distance[component.robot]);
        }
    }
    return result;
}

constexpr std::uint64_t sum(std::span<const std::uint32_t> distances) {
    std::uint64_t total = 0;
    for (const std::uint32_t d : distances) {
        total = checkedAdd(total, d);
    }
    return total;
}

constexpr std::uint64_t product(std::span<const std::uint64_t> counts) {
    std::uint64_t result = 1;
    for (const std::uint64_t count : counts) {
        result = checkedMultiply(result, count);
    }
    return result;
}

// The minimum total number of instructions for one region (validated, see "Supported domain").
constexpr std::uint64_t regionMinimum(const Region& region, std::size_t number = 1) {
    const RegionGraph graph = buildGraph(region);
    requireIsolatedRobots(graph, number, region.firstLine);
    const std::vector<std::uint32_t> distance = shelterDistances(graph, region);
    return sum(robotDistances(graph, distance));
}

constexpr std::vector<std::uint64_t> regionMinima(std::span<const Region> regions) {
    std::vector<std::uint64_t> minima;
    minima.reserve(regions.size());
    for (std::size_t i = 0; i < regions.size(); ++i) {
        minima.push_back(regionMinimum(regions[i], i + 1));
    }
    return minima;
}

constexpr std::uint64_t part1(std::span<const Region> regions) { return product(regionMinima(regions)); }


// ---- Part 2: broadcast instructions ----
//
// Every instruction moves all robots of a region in the same direction; a blocked robot stays where it
// is, and shelters are ordinary tiles (robots may leave them again). The goal is every robot on its
// shelter at the same time. Part 2 reuses Part 1's supported domain (requireIsolatedRobots): each
// robot is alone in its component with exactly one shelter, so robots never meet, the shelter of
// each robot is forced, and a region state is just the tuple of local robot positions. Its size is the
// product of the component sizes, so the search below is exponential in the number of robots in the
// worst case; nothing here is polynomial for arbitrary robot counts.

inline constexpr std::array<char, 4> commandLetters{'U', 'D', 'L', 'R'};

// One robot and its component. Local positions are vertex indices minus `first`.
struct Agent {
    std::uint32_t first = 0; // the component's first vertex
    std::uint32_t size = 0;  // the component's number of tiles
    std::uint32_t start = 0; // local robot position
    std::uint32_t goal = 0;  // local shelter position
    // Predecessors of position p for direction d (the positions d moves to p, p itself included when
    // blocked) are predecessors[d][predecessorStart[d][p] .. predecessorStart[d][p + 1]). Every position
    // has exactly one successor per direction, so each direction lists `size` predecessors in total.
    std::array<std::vector<std::uint32_t>, 4> predecessorStart;
    std::array<std::vector<std::uint32_t>, 4> predecessors;
};

// A validated region with one agent per robot (in component order) on Part 1's graph.
class Broadcast {
public:
    constexpr explicit Broadcast(const Region& region, std::size_t number = 1)
        : graph_(buildGraph(region)), number_(number), firstLine_(region.firstLine) {
        requireIsolatedRobots(graph_, number, region.firstLine);
        for (const Component& component : graph_.components) {
            if (component.robots == 0) {
                continue;
            }
            Agent agent;
            agent.first = component.first;
            agent.size = component.size;
            agent.start = component.robot - component.first;
            agent.goal = component.shelter - component.first;
            agents_.push_back(std::move(agent));
        }
        // The predecessor lists invert each direction's transition function (a counting sort by target).
        for (std::size_t a = 0; a < agents_.size(); ++a) {
            Agent& agent = agents_[a];
            for (std::size_t d = 0; d < 4; ++d) {
                std::vector<std::uint32_t>& start = agent.predecessorStart[d];
                std::vector<std::uint32_t>& list = agent.predecessors[d];
                start.assign(agent.size + std::size_t{1}, 0);
                for (std::uint32_t p = 0; p < agent.size; ++p) {
                    ++start[move(a, p, d) + std::size_t{1}];
                }
                for (std::uint32_t p = 0; p < agent.size; ++p) {
                    start[p + std::size_t{1}] += start[p];
                }
                list.resize(agent.size);
                std::vector<std::uint32_t> fill(start.begin(), start.end() - 1);
                for (std::uint32_t p = 0; p < agent.size; ++p) {
                    list[fill[move(a, p, d)]++] = p;
                }
            }
        }
    }

    constexpr const RegionGraph& graph() const { return graph_; }
    constexpr std::span<const Agent> agents() const { return agents_; }
    constexpr std::size_t number() const { return number_; }
    constexpr std::size_t firstLine() const { return firstLine_; }

    // Where direction d takes agent a from local position p (p itself when blocked).
    constexpr std::uint32_t move(std::size_t a, std::uint32_t p, std::size_t d) const {
        const std::uint32_t first = agents_[a].first;
        return graph_.next[first + p][d] - first;
    }

    // Every local position that direction d takes agent a to p from.
    constexpr std::span<const std::uint32_t> predecessors(std::size_t a, std::uint32_t p, std::size_t d) const {
        const Agent& agent = agents_[a];
        const std::uint32_t begin = agent.predecessorStart[d][p];
        const std::uint32_t end = agent.predecessorStart[d][p + std::size_t{1}];
        return std::span<const std::uint32_t>(agent.predecessors[d]).subspan(begin, end - begin);
    }

    constexpr std::vector<std::uint32_t> starts() const {
        std::vector<std::uint32_t> positions;
        for (const Agent& agent : agents_) {
            positions.push_back(agent.start);
        }
        return positions;
    }

    constexpr std::vector<std::uint32_t> goals() const {
        std::vector<std::uint32_t> positions;
        for (const Agent& agent : agents_) {
            positions.push_back(agent.goal);
        }
        return positions;
    }

    // Applies direction d to every robot; returns whether any robot moved.
    constexpr bool step(std::span<const std::uint32_t> from, std::size_t d, std::span<std::uint32_t> to) const {
        bool moved = false;
        for (std::size_t a = 0; a < agents_.size(); ++a) {
            to[a] = move(a, from[a], d);
            moved = moved || to[a] != from[a];
        }
        return moved;
    }

private:
    RegionGraph graph_;
    std::vector<Agent> agents_;
    std::size_t number_ = 1;
    std::size_t firstLine_ = 1;
};

// ---- State encoding ----
//
// Mixed radix: code = sum of position[a] * weight[a], weight[0] = 1, weight[a + 1] = weight[a] * size[a].
// This is the densest fixed encoding (codes 0 .. states - 1 with states = product of the sizes), and it
// fits whenever the product fits in 64 bits, which is checked once; then every partial sum is below
// `states`, so encoding cannot overflow. Fixed-width bit fields would need sum of bit_width(size - 1)
// bits instead (60 instead of 50 bits for twelve 17-tile components). Larger state spaces are rejected.
class StateCodec {
public:
    constexpr explicit StateCodec(std::span<const Agent> agents) {
        for (const Agent& agent : agents) {
            if (agent.size == 0) {
                throw std::invalid_argument("an agent has an empty component");
            }
            if (states_ > std::numeric_limits<std::uint64_t>::max() / agent.size) {
                throw UnsupportedLayout("the joint state of " + std::to_string(agents.size()) +
                                        " robots does not fit in 64 bits");
            }
            weights_.push_back(states_);
            sizes_.push_back(agent.size);
            states_ *= agent.size;
        }
    }

    constexpr std::uint64_t states() const { return states_; }
    // Bits needed to store any code (0 for a single state).
    constexpr int bits() const { return static_cast<int>(std::bit_width(states_ - 1)); }

    constexpr std::uint64_t encode(std::span<const std::uint32_t> positions) const {
        std::uint64_t code = 0;
        for (std::size_t a = 0; a < sizes_.size(); ++a) {
            if (positions[a] >= sizes_[a]) {
                throw std::out_of_range("position outside its component");
            }
            code += positions[a] * weights_[a];
        }
        return code;
    }

    constexpr void decode(std::uint64_t code, std::span<std::uint32_t> positions) const {
        if (code >= states_) {
            throw std::out_of_range("state code out of range");
        }
        for (std::size_t a = 0; a < sizes_.size(); ++a) {
            positions[a] = static_cast<std::uint32_t>(code % sizes_[a]);
            code /= sizes_[a];
        }
    }

private:
    std::vector<std::uint64_t> weights_;
    std::vector<std::uint32_t> sizes_;
    std::uint64_t states_ = 1;
};

// ---- Pair pattern databases ----
//
// For agents i and j, the exact number of broadcast instructions from every pair state (p, q) to
// (goal_i, goal_j) in the pair's own product graph: both robots move with the same direction and the
// other robots are ignored. A breadth-first search runs backwards from the joint goal. Moves are not
// invertible by the opposite direction (blocked robots and walls make many positions lead to one), so
// the reverse edges are enumerated explicitly: (q, r) reaches (p, s) with direction d exactly when q is
// a d-predecessor of p and r a d-predecessor of s, i.e. for every d the Cartesian product of the two
// predecessor lists. Each pair state is labelled once, at its BFS layer, which is its exact distance;
// states never labelled cannot reach the joint goal (`unreachable`). The table is dense: size_i * size_j
// entries, capped to keep the allocation bounded.

inline constexpr std::size_t maxDatabaseEntries = std::size_t{1} << 28; // 1 GiB of 32-bit distances

class PairDatabase {
public:
    constexpr PairDatabase(const Broadcast& broadcast, std::size_t first, std::size_t second)
        : first_(first), second_(second) {
        if (first == second || first >= broadcast.agents().size() || second >= broadcast.agents().size()) {
            throw std::invalid_argument("a pair database needs two different agents");
        }
        const Agent& a = broadcast.agents()[first];
        const Agent& b = broadcast.agents()[second];
        if (a.size > maxDatabaseEntries / b.size) {
            throw std::length_error("a pair database would exceed " + std::to_string(maxDatabaseEntries) + " entries");
        }
        width_ = b.size;
        distance_.assign(std::size_t{a.size} * b.size, unreachable);
        std::vector<std::uint32_t> queue; // indices fit: entries <= 2^28
        queue.reserve(distance_.size());
        const std::uint32_t goal = a.goal * width_ + b.goal;
        distance_[goal] = 0;
        queue.push_back(goal);
        for (std::size_t head = 0; head < queue.size(); ++head) {
            const std::uint32_t index = queue[head];
            const std::uint32_t p = index / width_;
            const std::uint32_t s = index % width_;
            const std::uint32_t next = distance_[index] + 1;
            for (std::size_t d = 0; d < 4; ++d) {
                for (const std::uint32_t q : broadcast.predecessors(first, p, d)) {
                    for (const std::uint32_t r : broadcast.predecessors(second, s, d)) {
                        const std::uint32_t previous = q * width_ + r;
                        if (distance_[previous] == unreachable) {
                            distance_[previous] = next;
                            queue.push_back(previous);
                        }
                    }
                }
            }
        }
        reachable_ = queue.size();
    }

    constexpr std::size_t first() const { return first_; }
    constexpr std::size_t second() const { return second_; }
    constexpr std::size_t entries() const { return distance_.size(); }
    constexpr std::size_t reachable() const { return reachable_; } // entries that can reach the goal
    constexpr std::uint32_t distance(std::uint32_t p, std::uint32_t q) const {
        return distance_[std::size_t{p} * width_ + q];
    }

private:
    std::size_t first_ = 0;
    std::size_t second_ = 0;
    std::uint32_t width_ = 0;
    std::vector<std::uint32_t> distance_;
    std::size_t reachable_ = 0;
};

// h(state) = max over the chosen pairs of the exact pair distance (`unreachable` if any pair cannot
// reach its goal). Why it is an exact lower bound, and consistent:
//   * Projection: applying a direction to the full state applies it to each robot independently, so the
//     pair (p_i, p_j) follows exactly the pair graph's edge for that direction. A full solution of length
//     L therefore projects onto a pair walk of length L that ends in (goal_i, goal_j): every pair problem
//     is a relaxation, its exact distance is <= L, and so is the maximum over pairs (admissible). If a
//     pair state cannot reach its goal, no full state containing it can.
//   * Consistency: for any direction, a pair distance drops by at most 1 along its own edge
//     (D(x) <= 1 + D(x') by BFS optimality), so h(s) = max D_k(s) <= max (1 + D_k(s')) = 1 + h(s'),
//     and h(goal) = 0.
// The pair problems overlap (robot i appears in k - 1 of them), so their sum would count shared
// instructions repeatedly and is not admissible; only the maximum is used.
class PairHeuristic {
public:
    // All pairs i < j.
    constexpr explicit PairHeuristic(const Broadcast& broadcast) {
        const std::size_t robots = broadcast.agents().size();
        for (std::size_t i = 0; i < robots; ++i) {
            for (std::size_t j = i + 1; j < robots; ++j) {
                databases_.emplace_back(broadcast, i, j);
            }
        }
    }

    // Only the given pairs (any subset still gives an admissible, consistent heuristic).
    constexpr PairHeuristic(const Broadcast& broadcast, std::span<const std::pair<std::size_t, std::size_t>> pairs) {
        for (const auto& [i, j] : pairs) {
            databases_.emplace_back(broadcast, i, j);
        }
    }

    constexpr std::uint32_t operator()(std::span<const std::uint32_t> positions) const {
        std::uint32_t best = 0;
        for (const PairDatabase& database : databases_) {
            const std::uint32_t d = database.distance(positions[database.first()], positions[database.second()]);
            if (d == unreachable) {
                return unreachable;
            }
            best = std::max(best, d);
        }
        return best;
    }

    constexpr std::span<const PairDatabase> databases() const { return databases_; }

private:
    std::vector<PairDatabase> databases_;
};

// ---- Search ----

enum class Method : std::uint8_t {
    single, // one robot: its Part 1 shortest-path distance
    pair,   // two robots: the pair database's exact start distance
    search, // three or more: A* with the pair heuristic
};

struct SearchStats {
    std::uint32_t initialHeuristic = 0;
    std::size_t databases = 0;
    std::uint64_t databaseEntries = 0;
    std::uint64_t reachableEntries = 0;
    std::uint64_t expanded = 0;   // states removed from the queue with their best g and expanded
    std::uint64_t discovered = 0; // distinct states that ever received a g score
    std::uint64_t pushes = 0;     // queue insertions (including improvements)
    std::uint64_t stale = 0;      // queue entries skipped because a better g was found later
    std::uint64_t peakQueue = 0;
};

struct BroadcastSolution {
    std::uint64_t instructions = 0;
    std::string commands; // one optimal sequence of 'U', 'D', 'L', 'R'
    Method method = Method::single;
    SearchStats stats;
};

namespace detail {

[[noreturn]] inline void noBroadcastSolution(const Broadcast& broadcast) {
    throw Unreachable(regionName(broadcast.number(), broadcast.firstLine()) +
                      ": no broadcast sequence brings every robot to its shelter at the same time");
}

// Follows an exact distance-to-goal function downhill: some direction always lowers it by exactly 1.
template <typename Distance>
constexpr std::string descend(const Broadcast& broadcast, Distance distance) {
    std::vector<std::uint32_t> positions = broadcast.starts();
    std::vector<std::uint32_t> next(positions.size());
    std::string commands;
    for (std::uint32_t remaining = distance(positions); remaining > 0; --remaining) {
        std::size_t d = 0;
        while (d < 4 && !(broadcast.step(positions, d, next) && distance(next) == remaining - 1)) {
            ++d;
        }
        if (d == 4) {
            throw std::logic_error("the distance table is not exact");
        }
        commands.push_back(commandLetters[d]);
        positions.swap(next);
    }
    return commands;
}

} // namespace detail

// A* over full states with the pair heuristic (any robot count >= 1; solveBroadcast uses it from three).
// best g scores live in a sparse hash map keyed by the state code, with each state's parent for the
// command sequence; the priority queue orders by f = g + h and then by larger g. Entries whose g is
// no longer the state's best are skipped (stale). A direction that moves no robot is a self-loop and is
// skipped; successors with an unreachable pair are dead and never stored. The search stops when the
// goal is removed from the queue: h is consistent, so every state on an optimal path is eventually
// queued with f <= C*, and the goal is removed with g = f = C*. Improvements of already discovered
// states are still applied and re-queued (never needed with a consistent h for expanded states, but
// cheap and always correct). The search is finite: every stored state has a g that only decreases, and
// the state space is finite; an empty queue proves that the goal is unreachable.
inline BroadcastSolution searchBroadcast(const Broadcast& broadcast, const PairHeuristic& heuristic) {
    const StateCodec codec(broadcast.agents());
    BroadcastSolution solution;
    solution.method = Method::search;
    SearchStats& stats = solution.stats;
    for (const PairDatabase& database : heuristic.databases()) {
        ++stats.databases;
        stats.databaseEntries += database.entries();
        stats.reachableEntries += database.reachable();
    }

    struct Node {
        std::uint64_t parent = 0;
        std::uint32_t g = 0;
        std::uint8_t command = 0;
    };
    struct Entry {
        std::uint64_t f = 0;
        std::uint32_t g = 0;
        std::uint64_t code = 0;
    };
    const auto later = [](const Entry& x, const Entry& y) { return x.f != y.f ? x.f > y.f : x.g < y.g; };
    std::priority_queue<Entry, std::vector<Entry>, decltype(later)> open(later);
    std::unordered_map<std::uint64_t, Node> nodes;

    const std::vector<std::uint32_t> start = broadcast.starts();
    const std::uint64_t startCode = codec.encode(start);
    const std::uint64_t goalCode = codec.encode(broadcast.goals());
    stats.initialHeuristic = heuristic(start);
    if (stats.initialHeuristic == unreachable) {
        detail::noBroadcastSolution(broadcast);
    }
    nodes.emplace(startCode, Node{startCode, 0, 0});
    open.push(Entry{stats.initialHeuristic, 0, startCode});
    stats.pushes = 1;

    std::vector<std::uint32_t> positions(start.size());
    std::vector<std::uint32_t> next(start.size());
    while (!open.empty()) {
        stats.peakQueue = std::max<std::uint64_t>(stats.peakQueue, open.size());
        const Entry entry = open.top();
        open.pop();
        if (entry.g != nodes.find(entry.code)->second.g) {
            ++stats.stale; // a better g was found after this entry was queued
            continue;
        }
        if (entry.code == goalCode) {
            stats.discovered = nodes.size();
            solution.instructions = entry.g;
            for (std::uint64_t code = goalCode; code != startCode;) {
                const Node& node = nodes.find(code)->second;
                solution.commands.push_back(commandLetters[node.command]);
                code = node.parent;
            }
            std::reverse(solution.commands.begin(), solution.commands.end());
            return solution;
        }
        ++stats.expanded;
        if (entry.g == std::numeric_limits<std::uint32_t>::max() - 1) {
            throw std::overflow_error("instruction count overflows 32 bits");
        }
        codec.decode(entry.code, positions);
        for (std::uint8_t d = 0; d < 4; ++d) {
            if (!broadcast.step(positions, d, next)) {
                continue; // no robot moved
            }
            const std::uint32_t h = heuristic(next);
            if (h == unreachable) {
                continue;
            }
            const std::uint32_t g = entry.g + 1;
            const std::uint64_t code = codec.encode(next);
            const auto [it, inserted] = nodes.try_emplace(code, Node{entry.code, g, d});
            if (!inserted) {
                if (g >= it->second.g) {
                    continue;
                }
                it->second = Node{entry.code, g, d};
            }
            open.push(Entry{std::uint64_t{g} + h, g, code});
            ++stats.pushes;
        }
    }
    stats.discovered = nodes.size();
    detail::noBroadcastSolution(broadcast);
}

// The minimum number of broadcast instructions for one region, with one optimal command sequence.
inline BroadcastSolution solveBroadcast(const Region& region, std::size_t number = 1) {
    const Broadcast broadcast(region, number);
    const std::size_t robots = broadcast.agents().size();
    if (robots >= 3) {
        return searchBroadcast(broadcast, PairHeuristic(broadcast));
    }
    BroadcastSolution solution;
    if (robots == 1) { // a single robot's broadcast distance is its Part 1 shortest-path distance
        const std::uint32_t first = broadcast.agents()[0].first;
        const std::vector<std::uint32_t> distance = shelterDistances(broadcast.graph(), region);
        const auto exact = [&](std::span<const std::uint32_t> positions) { return distance[first + positions[0]]; };
        solution.method = Method::single;
        solution.instructions = exact(broadcast.starts());
        solution.commands = detail::descend(broadcast, exact);
        return solution;
    }
    const PairDatabase database(broadcast, 0, 1);
    const auto exact = [&](std::span<const std::uint32_t> positions) {
        return database.distance(positions[0], positions[1]);
    };
    solution.method = Method::pair;
    solution.stats.databases = 1;
    solution.stats.databaseEntries = database.entries();
    solution.stats.reachableEntries = database.reachable();
    solution.stats.initialHeuristic = exact(broadcast.starts());
    if (solution.stats.initialHeuristic == unreachable) {
        detail::noBroadcastSolution(broadcast);
    }
    solution.instructions = solution.stats.initialHeuristic;
    solution.commands = detail::descend(broadcast, exact);
    return solution;
}

inline std::vector<std::uint64_t> broadcastMinima(std::span<const Region> regions) {
    std::vector<std::uint64_t> minima;
    minima.reserve(regions.size());
    for (std::size_t i = 0; i < regions.size(); ++i) {
        minima.push_back(solveBroadcast(regions[i], i + 1).instructions);
    }
    return minima;
}

inline std::uint64_t part2(std::span<const Region> regions) { return product(broadcastMinima(regions)); }
} // namespace day10
