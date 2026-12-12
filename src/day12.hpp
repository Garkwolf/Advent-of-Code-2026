#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace day12 {

// Depth convention: depth 0 is a single mundane room; depth d + 1 replaces every cell of a room's
// recursive template by that room's depth-d block. The puzzle deploys T recursively and expands
// eight more times before the mundane deployment, so it asks for depth 9.
inline constexpr unsigned part1Depth = 9;
inline constexpr char rootName = 'T';

// Coordinates, side lengths and path lengths are exact unsigned 64-bit integers. Block side
// lengths are computed with checked multiplication, and every distance sum is checked, so the
// solver either returns the exact answer or throws std::overflow_error. A block's area is never
// formed (19^20 cells at depth 9 of the actual input does not fit in 64 bits).
using Coordinate = std::uint64_t;
using Distance = std::uint64_t;
using RoomId = std::uint8_t;

// Distinct from every finite distance: a finite sum must stay below it.
inline constexpr Distance unreachable = std::numeric_limits<Distance>::max();

// a * b, or std::nullopt when the exact product does not fit.
constexpr std::optional<std::uint64_t> checkedMultiply(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) {
        return std::nullopt;
    }
    return a * b;
}

// a + b for finite distances, or std::nullopt when the sum would reach the sentinel.
constexpr std::optional<Distance> checkedDistanceSum(Distance a, Distance b) {
    if (a >= unreachable || b >= unreachable - a) {
        return std::nullopt;
    }
    return a + b;
}

// Side length of a depth-`depth` block: floorSide * templateSide^depth, or std::nullopt when it
// does not fit in 64 bits.
constexpr std::optional<Coordinate> sideAtDepth(std::uint64_t floorSide, std::uint64_t templateSide,
                                                unsigned depth) {
    std::optional<Coordinate> side = floorSide;
    for (unsigned level = 0; level < depth && side; ++level) {
        side = checkedMultiply(*side, templateSide);
    }
    return side;
}

// ---- Parsed input ----

struct Workshop {
    std::size_t templateSide = 0;     // B: recursive templates are B x B
    std::size_t floorSide = 0;        // M: mundane layouts are M x M
    std::vector<char> names;          // RoomId -> case-sensitive identifier
    std::vector<RoomId> templates;    // room r: cells [r * B * B, (r + 1) * B * B), row-major
    std::vector<std::uint8_t> floors; // room r: cells [r * M * M, (r + 1) * M * M), 1 = walkable
    RoomId root = 0;                  // the room named T

    std::size_t roomCount() const { return names.size(); }

    std::span<const RoomId> templateOf(RoomId room) const {
        const std::size_t cells = templateSide * templateSide;
        return std::span<const RoomId>(templates).subspan(room * cells, cells);
    }

    std::span<const std::uint8_t> floorOf(RoomId room) const {
        const std::size_t cells = floorSide * floorSide;
        return std::span<const std::uint8_t>(floors).subspan(room * cells, cells);
    }
};

// ---- Boundary summaries ----

enum class Side : std::uint8_t { north, east, south, west };

inline constexpr Side allSides[] = {Side::north, Side::east, Side::south, Side::west};

// A walkable cell on one side of a block. `offset` is the column for north / south and the row for
// east / west, counted from the block's top-left cell. A walkable corner cell lies on two sides and
// is therefore two portals (at distance 0), because it touches two different neighbors.
struct Portal {
    Side side = Side::north;
    Coordinate offset = 0;

    friend constexpr auto operator<=>(const Portal&, const Portal&) = default;
};

// Exact shortest-path distances inside one block between its useful portals. A portal is useful
// when its connected component (inside the block) contains at least one other portal; the others
// are dead ends for every path that has to continue elsewhere.
struct Summary {
    Coordinate side = 0;              // block side length in cells
    std::vector<Portal> portals;      // sorted by (side, offset)
    std::vector<Distance> distances;  // portals.size()^2, row-major; `unreachable` across components

    std::size_t size() const { return portals.size(); }

    Distance distance(std::size_t from, std::size_t to) const { return distances[from * size() + to]; }

    // Index range [first, last) of the portals on `which`.
    std::pair<std::size_t, std::size_t> range(Side which) const {
        const auto [first, last] = std::ranges::equal_range(portals, which, {}, &Portal::side);
        return {static_cast<std::size_t>(first - portals.begin()), static_cast<std::size_t>(last - portals.begin())};
    }

    friend bool operator==(const Summary&, const Summary&) = default;
};

// Allocation limits; exceeding one throws std::length_error instead of exhausting memory.
struct Limits {
    std::size_t maxPortals = std::size_t{1} << 11;  // per summary (dense matrix of maxPortals^2)
    std::size_t maxVertices = std::size_t{1} << 24; // per temporary composite graph
};

// Work done while computing one depth (all rooms together).
struct DepthStatistics {
    std::size_t totalPortals = 0;    // useful portals summed over all rooms
    std::size_t maxPortals = 0;      // largest summary
    std::size_t maxCandidates = 0;   // most outer portals before removing dead ends
    std::size_t maxVertices = 0;     // largest composite graph (0 at depth 0)
    std::size_t maxEdges = 0;        // directed edges of that size class
    std::size_t shortestPathRuns = 0; // BFS runs at depth 0, Dijkstra runs above

    void record(std::size_t portals, std::size_t candidates, std::size_t vertices, std::size_t edges,
                std::size_t runs) {
        totalPortals += portals;
        maxPortals = std::max(maxPortals, portals);
        maxCandidates = std::max(maxCandidates, candidates);
        maxVertices = std::max(maxVertices, vertices);
        maxEdges = std::max(maxEdges, edges);
        shortestPathRuns += runs;
    }
};

namespace detail {

inline constexpr std::size_t noLabel = std::numeric_limits<std::size_t>::max();
inline constexpr std::uint32_t noVertex = std::numeric_limits<std::uint32_t>::max();

[[noreturn]] inline void malformed(std::size_t line, const std::string& message) {
    throw std::invalid_argument("line " + std::to_string(line) + ": " + message);
}

[[noreturn]] inline void invalidRoom(char name, const std::string& message) {
    throw std::invalid_argument(std::string("room \"") + name + "\": " + message);
}

constexpr const char* sideName(Side side) {
    switch (side) {
    case Side::north: return "north";
    case Side::east: return "east";
    case Side::south: return "south";
    case Side::west: return "west";
    }
    return "?";
}

// Room identifiers: printable ASCII except space and the quote that delimits them.
constexpr bool isRoomName(char c) { return c > ' ' && c <= '~' && c != '"'; }

// Row-major index of the floor cell that `offset` designates on `side` of an n x n room.
constexpr std::size_t floorCell(Side side, std::size_t offset, std::size_t n) {
    switch (side) {
    case Side::north: return offset;
    case Side::east: return offset * n + (n - 1);
    case Side::south: return (n - 1) * n + offset;
    case Side::west: return offset * n;
    }
    return 0;
}

// For each candidate (given by its component label), whether another candidate shares the
// component. Labels are compared, never used as indices, so they may be arbitrary.
inline std::vector<bool> sharedComponents(std::span<const std::size_t> componentOf) {
    std::vector<std::size_t> sorted(componentOf.begin(), componentOf.end());
    std::ranges::sort(sorted);
    std::vector<bool> keep(componentOf.size());
    for (std::size_t i = 0; i < componentOf.size(); ++i) {
        const auto [first, last] = std::ranges::equal_range(sorted, componentOf[i]);
        keep[i] = last - first >= 2;
    }
    return keep;
}

inline void checkPortalLimit(std::size_t portals, const Limits& limits) {
    if (portals > limits.maxPortals) {
        throw std::length_error("a block summary needs " + std::to_string(portals) + " portals (limit " +
                                std::to_string(limits.maxPortals) + ")");
    }
}

// Unit-weight BFS over a mundane floor; `distance` receives the step count to every cell.
inline void floorDistances(std::span<const std::uint8_t> floor, std::size_t n, std::size_t source,
                           std::vector<Distance>& distance, std::vector<std::size_t>& queue) {
    distance.assign(floor.size(), unreachable);
    queue.clear();
    distance[source] = 0;
    queue.push_back(source);
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const std::size_t cell = queue[head];
        const std::size_t row = cell / n;
        const std::size_t column = cell % n;
        const auto visit = [&](std::size_t next) {
            if (floor[next] != 0 && distance[next] == unreachable) {
                distance[next] = distance[cell] + 1; // at most n * n - 1: cannot overflow
                queue.push_back(next);
            }
        };
        if (row > 0) visit(cell - n);
        if (row + 1 < n) visit(cell + n);
        if (column > 0) visit(cell - 1);
        if (column + 1 < n) visit(cell + 1);
    }
}

} // namespace detail

// ---- Parsing ----

// Format: blocks of non-blank lines separated by one or more blank lines. Each room is a header
// block `Room "X":` (X a printable ASCII character other than space and '"'; case-sensitive),
// followed by its B x B recursive template (room identifiers) and its M x M mundane layout ('#'
// wall, '.' walkable). All rooms share B and M, identifiers are unique, every template cell names a
// defined room, a room named T exists, and every mundane layout has exactly one walkable cell on
// each of its four outer walls (a walkable corner counts for both walls). LF or CRLF line endings,
// with or without a final newline.
inline Workshop parseWorkshop(std::string_view text) {
    struct Block {
        std::size_t firstLine = 0;
        std::vector<std::string_view> lines;
    };
    std::vector<Block> blocks;
    std::size_t lineNumber = 0;
    bool previousBlank = true;
    while (!text.empty()) {
        ++lineNumber;
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        if (line.find('\r') != std::string_view::npos) {
            detail::malformed(lineNumber, "stray carriage return");
        }
        if (line.empty()) {
            previousBlank = true;
            continue;
        }
        if (previousBlank) {
            blocks.push_back({lineNumber, {}});
        }
        blocks.back().lines.push_back(line);
        previousBlank = false;
    }

    if (blocks.empty()) {
        throw std::invalid_argument("the input defines no rooms");
    }

    Workshop workshop;
    std::vector<std::string_view> templateRows; // resolved after every room is known
    std::vector<std::size_t> templateLine;
    std::array<int, 128> idOf{};
    idOf.fill(-1);

    const auto readGrid = [](const Block& block, std::size_t& expected, const char* what) {
        const std::size_t n = block.lines.size();
        if (expected == 0) {
            expected = n;
        }
        if (n != expected) {
            detail::malformed(block.firstLine, std::string(what) + " has " + std::to_string(n) + " rows, expected " +
                                                   std::to_string(expected));
        }
        for (std::size_t row = 0; row < n; ++row) {
            if (block.lines[row].size() != n) {
                detail::malformed(block.firstLine + row, std::string(what) + " row has " +
                                                             std::to_string(block.lines[row].size()) +
                                                             " cells, expected " + std::to_string(n));
            }
        }
    };

    for (std::size_t index = 0; index < blocks.size(); index += 3) {
        const Block& header = blocks[index];
        const std::string_view title = header.lines.front();
        if (title.size() != 9 || !title.starts_with("Room \"") || !title.ends_with("\":") ||
            !detail::isRoomName(title[6])) {
            detail::malformed(header.firstLine, "expected a room header such as Room \"T\":");
        }
        if (header.lines.size() != 1) {
            detail::malformed(header.firstLine + 1, "expected a blank line after the room header");
        }
        const char name = title[6];
        if (idOf[static_cast<unsigned char>(name)] >= 0) {
            detail::malformed(header.firstLine, std::string("duplicate room \"") + name + "\"");
        }
        if (index + 2 >= blocks.size()) {
            detail::malformed(header.firstLine, std::string("room \"") + name +
                                                    "\" needs a recursive template and a mundane layout");
        }
        idOf[static_cast<unsigned char>(name)] = static_cast<int>(workshop.names.size());
        workshop.names.push_back(name);

        const Block& recursive = blocks[index + 1];
        readGrid(recursive, workshop.templateSide, "recursive template");
        for (std::size_t row = 0; row < recursive.lines.size(); ++row) {
            templateRows.push_back(recursive.lines[row]);
            templateLine.push_back(recursive.firstLine + row);
        }

        const Block& mundane = blocks[index + 2];
        readGrid(mundane, workshop.floorSide, "mundane layout");
        for (std::size_t row = 0; row < mundane.lines.size(); ++row) {
            for (const char cell : mundane.lines[row]) {
                if (cell != '#' && cell != '.') {
                    detail::malformed(mundane.firstLine + row, std::string("unexpected mundane cell '") + cell + "'");
                }
                workshop.floors.push_back(cell == '.' ? 1 : 0);
            }
        }
    }

    for (std::size_t row = 0; row < templateRows.size(); ++row) {
        for (const char cell : templateRows[row]) {
            const int id = static_cast<unsigned char>(cell) < idOf.size() ? idOf[static_cast<unsigned char>(cell)] : -1;
            if (id < 0) {
                detail::malformed(templateLine[row], std::string("template references undefined room '") + cell + "'");
            }
            workshop.templates.push_back(static_cast<RoomId>(id));
        }
    }

    const int root = idOf[static_cast<unsigned char>(rootName)];
    if (root < 0) {
        throw std::invalid_argument(std::string("the input defines no room \"") + rootName + "\"");
    }
    workshop.root = static_cast<RoomId>(root);

    const std::size_t n = workshop.floorSide;
    for (RoomId room = 0; room < workshop.roomCount(); ++room) {
        const std::span<const std::uint8_t> floor = workshop.floorOf(room);
        for (const Side side : allSides) {
            std::size_t doorways = 0;
            for (std::size_t offset = 0; offset < n; ++offset) {
                doorways += floor[detail::floorCell(side, offset, n)];
            }
            if (doorways != 1) {
                detail::invalidRoom(workshop.names[room], std::string("the ") + detail::sideName(side) +
                                                              " wall has " + std::to_string(doorways) +
                                                              " doorways, expected exactly one");
            }
        }
    }
    return workshop;
}

inline Workshop parseWorkshop(std::istream& input) {
    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (input.bad()) {
        throw std::runtime_error("failed to read the input");
    }
    return parseWorkshop(text);
}

// ---- Depth 0: mundane rooms ----

// Labels the floor's connected components, keeps the boundary cells that share a component with
// another portal, and runs one BFS per kept portal. Works for any boundary layout.
inline Summary summarizeFloor(std::span<const std::uint8_t> floor, std::size_t n, const Limits& limits = {},
                              DepthStatistics* statistics = nullptr) {
    if (n == 0 || floor.size() / n != n || floor.size() % n != 0) {
        throw std::invalid_argument("a mundane layout must be a non-empty square");
    }

    std::vector<std::size_t> label(floor.size(), detail::noLabel);
    std::vector<std::size_t> queue;
    std::vector<Distance> distance;
    for (std::size_t cell = 0; cell < floor.size(); ++cell) {
        if (floor[cell] != 0 && label[cell] == detail::noLabel) {
            detail::floorDistances(floor, n, cell, distance, queue);
            for (const std::size_t reached : queue) {
                label[reached] = cell;
            }
        }
    }

    std::vector<Portal> candidates;
    std::vector<std::size_t> cells;
    std::vector<std::size_t> labels;
    for (const Side side : allSides) {
        for (std::size_t offset = 0; offset < n; ++offset) {
            const std::size_t cell = detail::floorCell(side, offset, n);
            if (floor[cell] != 0) {
                candidates.push_back({side, offset});
                cells.push_back(cell);
                labels.push_back(label[cell]);
            }
        }
    }
    const std::vector<bool> keep = detail::sharedComponents(labels);

    Summary summary;
    summary.side = n;
    std::vector<std::size_t> keptCells;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (keep[i]) {
            summary.portals.push_back(candidates[i]);
            keptCells.push_back(cells[i]);
        }
    }
    const std::size_t p = summary.size();
    detail::checkPortalLimit(p, limits);
    summary.distances.assign(p * p, unreachable);
    for (std::size_t from = 0; from < p; ++from) {
        detail::floorDistances(floor, n, keptCells[from], distance, queue);
        for (std::size_t to = 0; to < p; ++to) {
            summary.distances[from * p + to] = distance[keptCells[to]];
        }
    }
    if (statistics != nullptr) {
        statistics->record(p, candidates.size(), 0, 0, p);
    }
    return summary;
}

// ---- Depth d + 1: recursive composition ----

// Summary of a block whose b x b template cells are filled with child blocks of side `childSide`,
// described by `children` (indexed by room id, all of the previous depth). Graph: one vertex per
// useful child portal; inside a child, an edge for every finite summary distance; between
// neighboring children, an edge of weight 1 joining the east (south) portal at offset k to the west
// (north) portal at the same offset k of the next child. The outer portals are the child portals
// on the block boundary; those that share a component with another outer portal are kept, and one
// Dijkstra run from each gives their exact distances.
inline Summary composeBlock(std::span<const RoomId> grid, std::size_t b, std::span<const Summary> children,
                            Coordinate childSide, const Limits& limits = {}, DepthStatistics* statistics = nullptr) {
    if (b == 0 || grid.size() / b != b || grid.size() % b != 0) {
        throw std::invalid_argument("a recursive template must be a non-empty square");
    }
    for (const RoomId id : grid) {
        if (id >= children.size()) {
            throw std::invalid_argument("a template cell names a room without a summary");
        }
        if (children[id].side != childSide) {
            throw std::logic_error("child summaries must all come from the previous depth");
        }
    }
    const std::optional<Coordinate> side = checkedMultiply(b, childSide);
    if (!side) {
        throw std::overflow_error("block side length does not fit in 64 bits");
    }
    const std::size_t childCount = grid.size();
    const std::size_t vertexLimit = std::min<std::size_t>(limits.maxVertices, detail::noVertex);

    // Vertices of child c are base[c], ..., base[c + 1] - 1, in its summary's portal order.
    std::vector<std::uint32_t> base(childCount + 1);
    std::size_t vertexCount = 0;
    for (std::size_t c = 0; c < childCount; ++c) {
        base[c] = static_cast<std::uint32_t>(vertexCount);
        vertexCount += children[grid[c]].size();
        if (vertexCount > vertexLimit) {
            throw std::length_error("a composite graph needs more than " + std::to_string(vertexLimit) + " vertices");
        }
    }
    base[childCount] = static_cast<std::uint32_t>(vertexCount);

    std::vector<std::uint32_t> owner(vertexCount);
    for (std::size_t c = 0; c < childCount; ++c) {
        std::fill(owner.begin() + base[c], owner.begin() + base[c + 1], static_cast<std::uint32_t>(c));
    }

    // Boundary crossings: equal offsets along the shared edge, both portals useful.
    std::vector<std::uint32_t> partner(vertexCount, detail::noVertex);
    std::size_t crossings = 0;
    const auto link = [&](std::size_t first, Side firstSide, std::size_t second, Side secondSide) {
        const Summary& a = children[grid[first]];
        const Summary& z = children[grid[second]];
        auto [i, iEnd] = a.range(firstSide);
        auto [j, jEnd] = z.range(secondSide);
        while (i < iEnd && j < jEnd) {
            if (a.portals[i].offset < z.portals[j].offset) {
                ++i;
            } else if (z.portals[j].offset < a.portals[i].offset) {
                ++j;
            } else {
                partner[base[first] + i] = base[second] + static_cast<std::uint32_t>(j);
                partner[base[second] + j] = base[first] + static_cast<std::uint32_t>(i);
                crossings += 2;
                ++i;
                ++j;
            }
        }
    };
    for (std::size_t row = 0; row < b; ++row) {
        for (std::size_t column = 0; column < b; ++column) {
            const std::size_t c = row * b + column;
            if (column + 1 < b) link(c, Side::east, c + 1, Side::west);
            if (row + 1 < b) link(c, Side::south, c + b, Side::north);
        }
    }

    const auto forEachEdge = [&](std::uint32_t u, auto&& visit) {
        const std::uint32_t c = owner[u];
        const Summary& child = children[grid[c]];
        const std::size_t p = child.size();
        const std::size_t q = u - base[c];
        for (std::size_t r = 0; r < p; ++r) {
            const Distance weight = child.distances[q * p + r];
            if (r != q && weight != unreachable) {
                visit(base[c] + static_cast<std::uint32_t>(r), weight);
            }
        }
        if (partner[u] != detail::noVertex) {
            visit(partner[u], Distance{1});
        }
    };

    std::size_t edgeCount = crossings;
    for (const RoomId id : grid) {
        const Summary& child = children[id];
        for (std::size_t i = 0; i < child.size(); ++i) {
            for (std::size_t j = 0; j < child.size(); ++j) {
                edgeCount += i != j && child.distance(i, j) != unreachable;
            }
        }
    }

    // Connected components of the whole graph (labels are vertex ids of a representative).
    std::vector<std::size_t> label(vertexCount, detail::noLabel);
    std::vector<std::uint32_t> stack;
    for (std::uint32_t start = 0; start < vertexCount; ++start) {
        if (label[start] != detail::noLabel) continue;
        label[start] = start;
        stack.push_back(start);
        while (!stack.empty()) {
            const std::uint32_t u = stack.back();
            stack.pop_back();
            forEachEdge(u, [&](std::uint32_t v, Distance) {
                if (label[v] == detail::noLabel) {
                    label[v] = start;
                    stack.push_back(v);
                }
            });
        }
    }

    // Outer portals in (side, offset) order: child k along a side covers offsets
    // [k * childSide, (k + 1) * childSide), all below *side, so no sum can overflow.
    std::vector<Portal> candidates;
    std::vector<std::uint32_t> candidateVertex;
    std::vector<std::size_t> candidateLabel;
    for (const Side which : allSides) {
        for (std::size_t k = 0; k < b; ++k) {
            const std::size_t c = which == Side::north   ? k
                                  : which == Side::east  ? k * b + (b - 1)
                                  : which == Side::south ? (b - 1) * b + k
                                                         : k * b;
            const Summary& child = children[grid[c]];
            const auto [first, last] = child.range(which);
            for (std::size_t i = first; i < last; ++i) {
                candidates.push_back({which, k * childSide + child.portals[i].offset});
                candidateVertex.push_back(base[c] + static_cast<std::uint32_t>(i));
                candidateLabel.push_back(label[base[c] + i]);
            }
        }
    }
    const std::vector<bool> keep = detail::sharedComponents(candidateLabel);

    Summary summary;
    summary.side = *side;
    std::vector<std::uint32_t> source;
    std::vector<std::uint32_t> targetIndex(vertexCount, detail::noVertex);
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (keep[i]) {
            targetIndex[candidateVertex[i]] = static_cast<std::uint32_t>(summary.size());
            summary.portals.push_back(candidates[i]);
            source.push_back(candidateVertex[i]);
        }
    }
    const std::size_t p = summary.size();
    detail::checkPortalLimit(p, limits);
    summary.distances.assign(p * p, unreachable);

    using Entry = std::pair<Distance, std::uint32_t>;
    std::vector<Entry> heap;
    std::vector<Distance> distance(vertexCount);
    for (std::size_t from = 0; from < p; ++from) {
        std::size_t remaining = static_cast<std::size_t>(
            std::ranges::count_if(source, [&](std::uint32_t v) { return label[v] == label[source[from]]; }));
        std::ranges::fill(distance, unreachable);
        heap.clear();
        distance[source[from]] = 0;
        heap.push_back({0, source[from]});
        while (!heap.empty()) {
            std::ranges::pop_heap(heap, std::greater<>{});
            const auto [d, u] = heap.back();
            heap.pop_back();
            if (d != distance[u]) continue; // stale entry
            if (targetIndex[u] != detail::noVertex) {
                summary.distances[from * p + targetIndex[u]] = d;
                if (--remaining == 0) break; // every outer portal of this component is settled
            }
            forEachEdge(u, [&](std::uint32_t v, Distance weight) {
                const std::optional<Distance> next = checkedDistanceSum(d, weight);
                if (!next) {
                    throw std::overflow_error("a path length does not fit in 64 bits");
                }
                if (*next < distance[v]) {
                    distance[v] = *next;
                    heap.push_back({*next, v});
                    std::ranges::push_heap(heap, std::greater<>{});
                }
            });
        }
    }
    if (statistics != nullptr) {
        statistics->record(p, candidates.size(), vertexCount, edgeCount, p);
    }
    return summary;
}

// Summaries of every room at `depth`, built bottom-up: each depth uses only the previous one.
inline std::vector<Summary> summarize(const Workshop& workshop, unsigned depth, const Limits& limits = {},
                                      std::vector<DepthStatistics>* statistics = nullptr) {
    if (!sideAtDepth(workshop.floorSide, workshop.templateSide, depth)) {
        throw std::overflow_error("depth " + std::to_string(depth) + ": the workshop side length does not fit in 64 bits");
    }
    if (statistics != nullptr) {
        statistics->assign(std::size_t{depth} + 1, DepthStatistics{});
    }
    std::vector<Summary> current;
    for (RoomId room = 0; room < workshop.roomCount(); ++room) {
        current.push_back(summarizeFloor(workshop.floorOf(room), workshop.floorSide, limits,
                                         statistics != nullptr ? &(*statistics)[0] : nullptr));
    }
    for (unsigned level = 1; level <= depth; ++level) {
        const Coordinate childSide = *sideAtDepth(workshop.floorSide, workshop.templateSide, level - 1);
        std::vector<Summary> next;
        next.reserve(current.size());
        for (RoomId room = 0; room < workshop.roomCount(); ++room) {
            next.push_back(composeBlock(workshop.templateOf(room), workshop.templateSide, current, childSide, limits,
                                        statistics != nullptr ? &(*statistics)[level] : nullptr));
        }
        current = std::move(next);
    }
    return current;
}

// ---- Query ----

// Fewest steps from a walkable cell of the leftmost column to one of the rightmost column, or
// std::nullopt when none is reachable. Every walkable cell of those columns is a west / east portal;
// the only ones a summary drops are alone in their component and so cannot reach the other side.
inline std::optional<Distance> crossingDistance(const Summary& summary) {
    const auto [westFirst, westLast] = summary.range(Side::west);
    const auto [eastFirst, eastLast] = summary.range(Side::east);
    Distance best = unreachable;
    for (std::size_t from = westFirst; from < westLast; ++from) {
        for (std::size_t to = eastFirst; to < eastLast; ++to) {
            best = std::min(best, summary.distance(from, to));
        }
    }
    if (best == unreachable) {
        return std::nullopt;
    }
    return best;
}

inline std::optional<Distance> shortestCrossing(const Workshop& workshop, unsigned depth, const Limits& limits = {},
                                                std::vector<DepthStatistics>* statistics = nullptr) {
    return crossingDistance(summarize(workshop, depth, limits, statistics)[workshop.root]);
}

inline std::optional<Distance> part1(const Workshop& workshop) { return shortestCrossing(workshop, part1Depth); }

static_assert(checkedMultiply(0, std::numeric_limits<std::uint64_t>::max()) == 0u);
static_assert(checkedMultiply(std::uint64_t{1} << 32, std::uint64_t{1} << 31) == std::uint64_t{1} << 63);
static_assert(!checkedMultiply(std::uint64_t{1} << 32, std::uint64_t{1} << 32));
static_assert(checkedDistanceSum(unreachable - 2, 1) == unreachable - 1);
static_assert(!checkedDistanceSum(unreachable - 1, 1));
static_assert(!checkedDistanceSum(unreachable, 0));
static_assert(sideAtDepth(5, 5, 9) == 9765625u);
static_assert(sideAtDepth(19, 19, 9) == 6131066257801u);
static_assert(sideAtDepth(19, 19, 14) == 15181127029874798299u);
static_assert(!sideAtDepth(19, 19, 15));
static_assert(sideAtDepth(7, 0, 0) == 7u && sideAtDepth(7, 0, 1) == 0u);

} // namespace day12
