#pragma once

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace day06 {

using Id = std::uint64_t;    // light label as written in the input (arbitrary, not positional)
using Index = std::uint32_t; // compact vertex number 0..V-1

inline constexpr std::size_t maxGridDegree = 4;

struct Vertex {
    Id id = 0;
    std::array<Index, maxGridDegree> neighbors{}; // first `degree` entries are valid
    std::uint8_t degree = 0;

    std::span<const Index> adjacent() const { return {neighbors.data(), degree}; }
};

struct Graph {
    std::vector<Vertex> vertices; // indexed by Index, in order of first appearance
    std::size_t edgeCount = 0;    // distinct undirected edges
};

// ---- Graph construction ----

// Maps arbitrary IDs to compact indices and stores each undirected edge once. Repeated declarations of
// an edge (in either direction) are ignored, so they cannot inflate degrees. A light with more than four
// distinct neighbors cannot belong to a square grid and is rejected.
class GraphBuilder {
public:
    Index addLight(Id id) {
        const auto [entry, inserted] = indexOf_.try_emplace(id, static_cast<Index>(graph_.vertices.size()));
        if (inserted) {
            graph_.vertices.push_back({id});
        }
        return entry->second;
    }

    void addConnection(Id a, Id b) {
        if (a == b) {
            throw std::invalid_argument("light " + std::to_string(a) + " is connected to itself");
        }
        const Index u = addLight(a);
        const Index v = addLight(b);
        for (const Index existing : graph_.vertices[u].adjacent()) {
            if (existing == v) {
                return; // duplicate declaration
            }
        }
        link(u, v);
        link(v, u);
        ++graph_.edgeCount;
    }

    Graph build() && { return std::move(graph_); }

private:
    void link(Index from, Index to) {
        Vertex& vertex = graph_.vertices[from];
        if (vertex.degree == maxGridDegree) {
            throw std::invalid_argument("light " + std::to_string(vertex.id) +
                                        " has more than 4 neighbors, so it cannot be in a square grid");
        }
        vertex.neighbors[vertex.degree++] = to;
    }

    Graph graph_;
    std::unordered_map<Id, Index> indexOf_;
};

// ---- Parsing ----

namespace detail {

// Unsigned decimal without sign or redundant leading zeros ("07" and "7" would otherwise alias).
inline Id parseId(std::string_view text, std::size_t lineNumber) {
    Id id = 0;
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, id);
    if (error != std::errc{} || end != last || (text.size() > 1 && text.front() == '0')) {
        throw std::invalid_argument("line " + std::to_string(lineNumber) + ": invalid light ID \"" +
                                    std::string(text) + "\"");
    }
    return id;
}

} // namespace detail

// One "ID-neighbor1,neighbor2,..." declaration per line; lines and neighbors may appear in any order and a
// light may appear only as a neighbor. "ID-" (no neighbors) declares an isolated light, which only a 1x1
// grid can contain. Blank lines and a trailing '\r' are ignored; no other whitespace is allowed.
inline Graph parseGraph(std::istream& input) {
    GraphBuilder builder;
    std::string line;
    std::size_t lineNumber = 0;
    bool anyDeclaration = false;

    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        const std::string_view text = line;
        const std::size_t dash = text.find('-');
        if (dash == std::string_view::npos) {
            throw std::invalid_argument("line " + std::to_string(lineNumber) +
                                        ": expected \"ID-neighbor1,neighbor2,...\"");
        }
        const Id light = detail::parseId(text.substr(0, dash), lineNumber);
        builder.addLight(light);

        std::string_view neighbors = text.substr(dash + 1);
        while (!neighbors.empty()) {
            const std::size_t comma = neighbors.find(',');
            const Id neighbor = detail::parseId(neighbors.substr(0, comma), lineNumber);
            if (neighbor == light) {
                throw std::invalid_argument("line " + std::to_string(lineNumber) + ": light " +
                                            std::to_string(light) + " is connected to itself");
            }
            builder.addConnection(light, neighbor);
            if (comma == std::string_view::npos) {
                break;
            }
            neighbors.remove_prefix(comma + 1);
            if (neighbors.empty()) {
                throw std::invalid_argument("line " + std::to_string(lineNumber) + ": trailing ','");
            }
        }
        anyDeclaration = true;
    }

    if (input.bad()) {
        throw std::runtime_error("I/O error while reading input");
    }
    if (!anyDeclaration) {
        throw std::invalid_argument("input contains no lights");
    }
    return std::move(builder).build();
}

// ---- Shared grid helpers ----

inline constexpr std::uint32_t unreached = std::numeric_limits<std::uint32_t>::max();

// Side n of the grid: requires V = n^2 lights and E = 2n(n-1) edges (cheap consistency checks only).
inline std::size_t gridSide(const Graph& graph) {
    const std::size_t count = graph.vertices.size();
    if (count == 0) {
        throw std::invalid_argument("graph contains no lights");
    }
    std::size_t side = 1;
    while ((side + 1) * (side + 1) <= count) {
        ++side;
    }
    if (side * side != count) {
        throw std::invalid_argument(std::to_string(count) + " lights cannot form a square grid");
    }
    if (graph.edgeCount != 2 * side * (side - 1)) {
        throw std::invalid_argument("edge count does not match a " + std::to_string(side) + "x" +
                                    std::to_string(side) + " grid");
    }
    return side;
}

// Multi-source BFS: the number of steps from each light to the nearest light in `sources`.
inline std::vector<std::uint32_t> distancesFrom(const Graph& graph, std::vector<Index> sources) {
    std::vector<std::uint32_t> distance(graph.vertices.size(), unreached);
    for (const Index source : sources) {
        distance[source] = 0;
    }
    std::vector<Index>& queue = sources; // the sources are the first queue entries
    queue.reserve(graph.vertices.size());
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const Index current = queue[head];
        for (const Index next : graph.vertices[current].adjacent()) {
            if (distance[next] == unreached) {
                distance[next] = distance[current] + 1;
                queue.push_back(next);
            }
        }
    }
    return distance;
}

// ---- Part 1: center detection ----

// Multi-source BFS from every boundary light (degree < 4): the number of steps from each light to the
// nearest boundary light. In an n x n grid this is min(r, c, n-1-r, n-1-c) for the light at (r, c).
inline std::vector<std::uint32_t> boundaryDistances(const Graph& graph) {
    std::vector<Index> boundary;
    boundary.reserve(graph.vertices.size());
    for (Index v = 0; v < graph.vertices.size(); ++v) {
        if (graph.vertices[v].degree < maxGridDegree) {
            boundary.push_back(v);
        }
    }
    return distancesFrom(graph, std::move(boundary));
}

// ID of the light at the geometric center of an n x n grid, n odd.
//
// Contract: the graph is a square grid. Cheap consistency checks reject obvious violations (a vertex count
// that is not an odd square, a wrong edge count, degree > 4, disconnection, or a deepest light that is not
// unique at depth (n-1)/2), but this is not a full grid-isomorphism check.
inline Id findCenter(const Graph& graph) {
    const std::size_t side = gridSide(graph);
    if (side % 2 == 0) {
        throw std::invalid_argument("a " + std::to_string(side) + "x" + std::to_string(side) +
                                    " grid has no unique center");
    }

    const std::vector<std::uint32_t> distance = boundaryDistances(graph);
    const auto centerDepth = static_cast<std::uint32_t>((side - 1) / 2);
    std::optional<Index> center;
    for (Index v = 0; v < graph.vertices.size(); ++v) {
        if (distance[v] == unreached || distance[v] > centerDepth) {
            throw std::invalid_argument("graph is not a square grid");
        }
        if (distance[v] == centerDepth) {
            if (center) {
                throw std::invalid_argument("graph is not a square grid: center is not unique");
            }
            center = v;
        }
    }
    if (!center) {
        throw std::invalid_argument("graph is not a square grid: no light at the center depth");
    }
    return graph.vertices[*center].id;
}

// ---- Part 2: placing the grid in the plane ----

using Coordinate = std::int64_t;

struct Point {
    Coordinate x = 0;
    Coordinate y = 0;

    friend constexpr bool operator==(const Point&, const Point&) = default;
};

struct Anchor {
    Id id = 0;
    Point position;
};

// Anchor coordinates are limited so that translations and transformed points cannot overflow.
inline constexpr Coordinate maxAnchorMagnitude = Coordinate{1} << 62;

// One of the eight symmetries of the square lattice as an axis permutation plus sign changes:
// (u, v) = swapAxes ? (y, x) : (x, y), then (signX * u, signY * v). Determinant -1 means a reflection.
struct Orientation {
    bool swapAxes = false;
    Coordinate signX = 1;
    Coordinate signY = 1;

    constexpr Point apply(Point p) const {
        const Point swapped = swapAxes ? Point{p.y, p.x} : p;
        return {signX * swapped.x, signY * swapped.y};
    }
    constexpr bool isReflection() const { return (swapAxes ? -1 : 1) * signX * signY < 0; }
};

inline constexpr std::array<Orientation, 8> orientations{{
    {false, 1, 1}, {false, 1, -1}, {false, -1, 1}, {false, -1, -1},
    {true, 1, 1},  {true, 1, -1},  {true, -1, 1},  {true, -1, -1},
}};

struct Transform {
    Orientation orientation;
    Point translation;

    constexpr Point apply(Point local) const {
        const Point turned = orientation.apply(local);
        return {turned.x + translation.x, turned.y + translation.y};
    }
};

struct TransformSet {
    std::array<Transform, orientations.size()> items{};
    std::size_t count = 0;

    constexpr std::span<const Transform> view() const { return {items.data(), count}; }
};

// Every orientation + translation mapping each local point onto its anchor: the translation is fixed by the
// first anchor, the remaining anchors only confirm or reject the orientation. Precondition: equal, non-zero
// sizes. Exact integer arithmetic (local coordinates < 2^32, anchors bounded by maxAnchorMagnitude).
constexpr TransformSet matchingTransforms(std::span<const Point> locals, std::span<const Anchor> anchors) {
    TransformSet matches;
    for (const Orientation& orientation : orientations) {
        const Point turned = orientation.apply(locals[0]);
        const Transform candidate{orientation,
                                  {anchors[0].position.x - turned.x, anchors[0].position.y - turned.y}};
        bool fits = true;
        for (std::size_t k = 1; k < anchors.size() && fits; ++k) {
            fits = candidate.apply(locals[k]) == anchors[k].position;
        }
        if (fits) {
            matches.items[matches.count++] = candidate;
        }
    }
    return matches;
}

inline constexpr Index missingLight = std::numeric_limits<Index>::max();

// Indices of the requested IDs in one pass over the lights (k = ids.size() is tiny); throws if one is absent.
inline std::vector<Index> indicesOf(const Graph& graph, std::span<const Id> ids) {
    std::vector<Index> indices(ids.size(), missingLight);
    for (Index v = 0; v < graph.vertices.size(); ++v) {
        for (std::size_t k = 0; k < ids.size(); ++k) {
            if (graph.vertices[v].id == ids[k]) {
                indices[k] = v;
            }
        }
    }
    for (std::size_t k = 0; k < ids.size(); ++k) {
        if (indices[k] == missingLight) {
            throw std::invalid_argument("light " + std::to_string(ids[k]) + " does not exist");
        }
    }
    return indices;
}

// Local coordinates {row, column} of the requested lights, from BFS distances to two adjacent corners:
// with corner O at (0, 0) and the adjacent corner A at (0, n-1), Manhattan distances give
//     d_O = r + c,   d_A = r + (n-1-c)   =>   r = (d_O + d_A - (n-1)) / 2,   c = (d_O - d_A + (n-1)) / 2.
// O is the `originChoice`-th corner (0..3, by index) and A the `adjacentChoice`-th (0..1) of the two corners
// at distance n-1 from O (the third one is opposite, at 2(n-1)). Every choice yields one of the eight
// symmetric frames, so the final placement does not depend on it. Two BFS passes; only the requested
// lights get coordinates.
inline std::vector<Point> localCoordinates(const Graph& graph, std::span<const Index> lights,
                                           std::size_t originChoice = 0, std::size_t adjacentChoice = 0) {
    if (originChoice >= 4 || adjacentChoice >= 2) {
        throw std::invalid_argument("invalid corner choice");
    }
    const std::size_t side = gridSide(graph);
    std::vector<Point> locals(lights.size());
    if (side == 1) {
        return locals; // the only light is at (0, 0)
    }

    std::vector<Index> corners;
    for (Index v = 0; v < graph.vertices.size(); ++v) {
        if (graph.vertices[v].degree == 2) {
            corners.push_back(v);
        }
    }
    if (corners.size() != 4) {
        throw std::invalid_argument("graph is not a square grid: expected 4 corners");
    }

    const auto edge = static_cast<std::uint32_t>(side - 1);
    const std::vector<std::uint32_t> fromOrigin = distancesFrom(graph, {corners[originChoice]});
    std::vector<Index> adjacentCorners;
    for (const Index corner : corners) {
        if (fromOrigin[corner] == edge) {
            adjacentCorners.push_back(corner);
        }
    }
    if (adjacentCorners.size() != 2) {
        throw std::invalid_argument("graph is not a square grid: corners are not n-1 apart");
    }
    const std::vector<std::uint32_t> fromAdjacent = distancesFrom(graph, {adjacentCorners[adjacentChoice]});

    for (std::size_t k = 0; k < lights.size(); ++k) {
        const auto o = static_cast<Coordinate>(fromOrigin[lights[k]]);
        const auto a = static_cast<Coordinate>(fromAdjacent[lights[k]]);
        const Coordinate twiceRow = o + a - edge;
        const Coordinate twiceColumn = o - a + edge;
        if (fromOrigin[lights[k]] == unreached || fromAdjacent[lights[k]] == unreached || twiceRow < 0 ||
            twiceColumn < 0 || twiceRow % 2 != 0 || twiceRow > 2 * Coordinate{edge} ||
            twiceColumn > 2 * Coordinate{edge}) {
            throw std::invalid_argument("graph is not a square grid: inconsistent corner distances");
        }
        locals[k] = {twiceRow / 2, twiceColumn / 2};
    }
    return locals;
}

// Global coordinates of light `target` once the grid is rotated / reflected and translated so that every
// anchor lies at its given position.
//
// Contract: at least one anchor; anchor IDs and the target must exist; |anchor coordinate| <= 2^62. Throws
// std::invalid_argument when no placement satisfies all anchors, or when the satisfying placements disagree
// on the target's position (e.g. collinear anchors leave a reflection free). A non-unique placement is
// accepted when the target's position is nevertheless determined (e.g. the target is an anchor).
inline Point locate(const Graph& graph, std::span<const Anchor> anchors, Id target) {
    if (anchors.empty()) {
        throw std::invalid_argument("at least one anchor is required");
    }
    std::vector<Id> ids;
    ids.reserve(anchors.size() + 1);
    for (const Anchor& anchor : anchors) {
        if (anchor.position.x < -maxAnchorMagnitude || anchor.position.x > maxAnchorMagnitude ||
            anchor.position.y < -maxAnchorMagnitude || anchor.position.y > maxAnchorMagnitude) {
            throw std::invalid_argument("anchor coordinates of light " + std::to_string(anchor.id) +
                                        " are out of range");
        }
        ids.push_back(anchor.id);
    }
    ids.push_back(target);

    const std::vector<Point> locals = localCoordinates(graph, indicesOf(graph, ids));
    const TransformSet matches = matchingTransforms(std::span(locals).first(anchors.size()), anchors);
    if (matches.count == 0) {
        throw std::invalid_argument("no rotation, reflection and translation of the grid fits all anchors");
    }
    const Point position = matches.items[0].apply(locals.back());
    for (const Transform& transform : matches.view()) {
        if (transform.apply(locals.back()) != position) {
            throw std::invalid_argument("the anchors do not determine the position of light " +
                                        std::to_string(target) + " uniquely");
        }
    }
    return position;
}

} // namespace day06
