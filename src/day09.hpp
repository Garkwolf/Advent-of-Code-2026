#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace day09 {

// ---- Directions and trace shapes ----

// One bit per direction; a tile's connections form a 4-bit mask.
using DirectionMask = std::uint8_t;
inline constexpr DirectionMask north = 1;
inline constexpr DirectionMask east = 2;
inline constexpr DirectionMask south = 4;
inline constexpr DirectionMask west = 8;
inline constexpr std::array<DirectionMask, 4> allDirections{north, east, south, west};

// The direction(s) as seen from the neighbor: north <-> south, east <-> west (a 2-bit rotation).
constexpr DirectionMask opposite(DirectionMask directions) {
    return static_cast<DirectionMask>(((directions << 2) | (directions >> 2)) & 0xF);
}

struct Shape {
    char symbol;
    DirectionMask directions;
    std::uint64_t cost; // base printing cost
};

inline constexpr std::array<Shape, 6> shapes{{
    {'|', north | south, 2},
    {'-', east | west, 3},
    {'F', south | east, 5},
    {'7', south | west, 7},
    {'L', north | east, 11},
    {'J', north | west, 13},
}};

constexpr const Shape* shapeBySymbol(char symbol) {
    for (const Shape& shape : shapes) {
        if (shape.symbol == symbol) {
            return &shape;
        }
    }
    return nullptr;
}

constexpr const Shape* shapeByDirections(DirectionMask directions) {
    for (const Shape& shape : shapes) {
        if (shape.directions == directions) {
            return &shape;
        }
    }
    return nullptr;
}

// ---- Board ----

// One byte per tile: a trace stores its two directions, an unknown trace stores 0 and an
// obstruction stores a value outside the direction bits.
class Tile {
public:
    constexpr Tile() = default; // an unknown trace

    static constexpr Tile unknown() { return Tile(); }
    static constexpr Tile obstruction() { return Tile(obstructionBits); }
    static constexpr Tile trace(DirectionMask directions) {
        if (shapeByDirections(directions) == nullptr) {
            throw std::invalid_argument("a trace connects exactly two directions");
        }
        return Tile(directions);
    }

    constexpr bool isObstruction() const { return bits_ == obstructionBits; }
    constexpr bool isUnknown() const { return bits_ == 0; }
    constexpr bool isTrace() const { return !isObstruction() && !isUnknown(); }
    constexpr DirectionMask directions() const { return isTrace() ? bits_ : DirectionMask{0}; }
    constexpr const Shape* shape() const { return shapeByDirections(directions()); } // nullptr unless a trace
    constexpr char symbol() const { return isObstruction() ? '#' : isUnknown() ? '.' : shape()->symbol; }

    friend constexpr bool operator==(Tile, Tile) = default;

private:
    static constexpr std::uint8_t obstructionBits = 0x10;
    constexpr explicit Tile(std::uint8_t bits) : bits_(bits) {}
    std::uint8_t bits_ = 0;
};

constexpr std::optional<Tile> tileFromSymbol(char symbol) {
    if (symbol == '#') {
        return Tile::obstruction();
    }
    if (symbol == '.') {
        return Tile::unknown();
    }
    if (const Shape* shape = shapeBySymbol(symbol)) {
        return Tile::trace(shape->directions);
    }
    return std::nullopt;
}

// Rectangular, row-major.
struct Board {
    std::size_t height = 0;
    std::size_t width = 0;
    std::vector<Tile> tiles;

    constexpr Tile at(std::size_t row, std::size_t column) const { return tiles[row * width + column]; }

    friend constexpr bool operator==(const Board&, const Board&) = default;
};

// One line per row, each ending in '\n'.
constexpr std::string render(const Board& board) {
    std::string text;
    for (std::size_t row = 0; row < board.height; ++row) {
        for (std::size_t column = 0; column < board.width; ++column) {
            text += board.at(row, column).symbol();
        }
        text += '\n';
    }
    return text;
}

namespace detail {

[[noreturn]] inline void fail(std::size_t lineNumber, const std::string& message) {
    throw std::invalid_argument("line " + std::to_string(lineNumber) + ": " + message);
}

[[noreturn]] inline void failCharacter(std::size_t lineNumber, std::size_t column, char symbol) {
    fail(lineNumber, "column " + std::to_string(column) + ": unexpected character (code " +
                         std::to_string(static_cast<unsigned char>(symbol)) + ")");
}

constexpr std::uint64_t checkedAdd(std::uint64_t a, std::uint64_t b) {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) {
        throw std::overflow_error("print time arithmetic overflows 64 bits");
    }
    return a + b;
}

constexpr std::uint64_t checkedMultiply(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) {
        throw std::overflow_error("print time arithmetic overflows 64 bits");
    }
    return a * b;
}

// The board is non-empty and its tile count is height * width (computed without overflow).
constexpr void checkDimensions(const Board& board) {
    if (board.height == 0 || board.width == 0) {
        throw std::invalid_argument("the board is empty");
    }
    if (board.width > std::numeric_limits<std::size_t>::max() / board.height ||
        board.tiles.size() != board.height * board.width) {
        throw std::invalid_argument("the tile count does not match the board dimensions");
    }
}

} // namespace detail

// One row per line (LF or CRLF, final newline optional), all of the same length, using only
// '#', '.', '|', '-', 'F', '7', 'L' and 'J'. Blank lines are allowed only after the board.
constexpr Board parseBoard(std::string_view text) {
    Board board;
    std::size_t lineNumber = 0;
    bool blankLineSeen = false;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (line.empty()) {
            blankLineSeen = true;
            continue;
        }
        if (blankLineSeen) {
            detail::fail(lineNumber, "blank line inside the board");
        }
        if (board.height == 0) {
            board.width = line.size();
        } else if (line.size() != board.width) {
            detail::fail(lineNumber, "row has " + std::to_string(line.size()) + " tiles, expected " +
                                         std::to_string(board.width));
        }
        for (std::size_t column = 0; column < line.size(); ++column) {
            const std::optional<Tile> tile = tileFromSymbol(line[column]);
            if (!tile) {
                detail::failCharacter(lineNumber, column + 1, line[column]);
            }
            board.tiles.push_back(*tile);
        }
        ++board.height;
    }
    if (board.height == 0) {
        throw std::invalid_argument("empty input: no board");
    }
    return board;
}

inline Board parseBoard(std::istream& input) {
    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (input.bad()) {
        throw std::runtime_error("cannot read the input");
    }
    return parseBoard(std::string_view(text));
}

// ---- Constraint propagation ----
//
// Every non-obstruction tile is a vertex; every pair of horizontally or vertically adjacent
// non-obstruction tiles shares one potential edge, whose state is unknown, connected or
// disconnected. Boundary edges and edges into obstructions do not exist (always disconnected).
// Original traces fix all of their edges. Each tile needs exactly two connected edges, so with
// c connected and u unknown edges:
//   c == 2      -> every unknown edge is disconnected (a third connection would exceed two);
//   c + u == 2  -> every unknown edge is connected (two connections need every remaining one);
//   c > 2 or c + u < 2 -> no complete board exists (contradiction).
// Both rules hold in every complete board consistent with the current states, so a deduction
// never excludes a solution. Edges only move from unknown to decided, so there are at most E
// transitions; a tile is revisited only when one of its edges changes, so the work is
// O(V + E). The rules are monotone, so the fixed point does not depend on the visiting order.

enum class EdgeState : std::uint8_t { unknown, connected, disconnected };

// No complete board is consistent with the original traces, boundaries and obstructions.
class Contradiction : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct PropagationStats {
    std::size_t potentialEdges = 0;       // between two adjacent non-obstruction tiles
    std::size_t originalConnected = 0;    // fixed by original traces
    std::size_t originalDisconnected = 0;
    std::size_t deducedConnected = 0;     // fixed by propagation
    std::size_t deducedDisconnected = 0;
    std::size_t externallyDisconnected = 0; // through disconnect(), e.g. by the premature-cycle rule
    std::size_t queuePushes = 0;
    std::size_t queuePops = 0;

    constexpr std::size_t unknownEdges() const {
        return potentialEdges - originalConnected - originalDisconnected - deducedConnected - deducedDisconnected -
               externallyDisconnected;
    }
};

namespace detail {

// Tiles are reported with zero-based row and column, as in the position factor.
[[noreturn]] inline void contradiction(std::size_t row, std::size_t column, const char* reason) {
    throw Contradiction("tile at row " + std::to_string(row) + ", column " + std::to_string(column) + ": " +
                        reason);
}

} // namespace detail

class TraceNetwork {
public:
    // Applies the original traces, boundaries and obstructions; throws Contradiction if they conflict.
    explicit constexpr TraceNetwork(const Board& board) : board_(board) {
        detail::checkDimensions(board_);
        const std::size_t count = board_.tiles.size();
        if (count > std::numeric_limits<std::size_t>::max() / 2) {
            throw std::length_error("the board has too many tiles");
        }
        edges_.assign(2 * count, EdgeState::disconnected);
        vertices_.assign(count, Vertex{});

        for (std::size_t tile = 0; tile < count; ++tile) {
            if (board_.tiles[tile].isObstruction()) {
                continue;
            }
            for (const DirectionMask direction : {east, south}) {
                const std::size_t other = neighbor(tile, direction);
                if (other != noTile && !board_.tiles[other].isObstruction()) {
                    edges_[edgeIndex(tile, direction)] = EdgeState::unknown;
                    vertices_[tile].unknown |= direction;
                    vertices_[other].unknown |= opposite(direction);
                    ++stats_.potentialEdges;
                }
            }
        }

        for (std::size_t tile = 0; tile < count; ++tile) {
            const DirectionMask traced = board_.tiles[tile].directions();
            if (traced == 0) {
                continue;
            }
            for (const DirectionMask direction : allDirections) {
                const bool wanted = (traced & direction) != 0;
                const std::size_t other = neighbor(tile, direction);
                if (other == noTile || board_.tiles[other].isObstruction()) {
                    if (wanted) {
                        fail(tile, other == noTile ? "the trace leads off the board"
                                                   : "the trace leads into an obstruction");
                    }
                    continue;
                }
                if (decide(tile, direction, wanted ? EdgeState::connected : EdgeState::disconnected)) {
                    ++(wanted ? stats_.originalConnected : stats_.originalDisconnected);
                }
            }
        }

        for (std::size_t tile = 0; tile < count; ++tile) {
            if (!board_.tiles[tile].isObstruction()) {
                enqueue(tile);
            }
        }
    }

    // Applies both local rules until nothing changes; throws Contradiction if no complete board
    // remains. Can be called again after further edges are decided from outside (see disconnect).
    constexpr void propagate() {
        while (head_ < queue_.size()) {
            const std::size_t tile = queue_[head_++];
            vertices_[tile].queued = false;
            ++stats_.queuePops;
            settle(tile);
        }
        queue_.clear();
        head_ = 0;
    }

    // The original board plus every tile whose two connections are known.
    constexpr Board reconstruct() const {
        Board result = board_;
        for (std::size_t tile = 0; tile < result.tiles.size(); ++tile) {
            if (result.tiles[tile].isUnknown() && std::popcount(vertices_[tile].connected) == 2) {
                result.tiles[tile] = Tile::trace(vertices_[tile].connected);
            }
        }
        return result;
    }

    // Decides an edge as disconnected on the basis of a deduction made outside the local rules,
    // and queues both endpoints for the next propagate(). Returns false if it already was.
    constexpr bool disconnect(std::size_t row, std::size_t column, DirectionMask direction) {
        if (edge(row, column, direction) == EdgeState::connected) {
            fail(index(row, column), "a connected edge cannot be disconnected");
        }
        const std::size_t tile = index(row, column);
        if (neighbor(tile, direction) == noTile || !decide(tile, direction, EdgeState::disconnected)) {
            return false;
        }
        enqueue(tile);
        ++stats_.externallyDisconnected;
        return true;
    }

    // Edges leaving the board or touching an obstruction are disconnected.
    constexpr EdgeState edge(std::size_t row, std::size_t column, DirectionMask direction) const {
        if (std::popcount(direction) != 1 || direction > west) {
            throw std::invalid_argument("expected a single direction");
        }
        const std::size_t tile = index(row, column);
        return neighbor(tile, direction) == noTile ? EdgeState::disconnected
                                                   : edges_[edgeIndex(tile, direction)];
    }

    constexpr DirectionMask connectedDirections(std::size_t row, std::size_t column) const {
        return vertices_[index(row, column)].connected;
    }

    constexpr DirectionMask unknownDirections(std::size_t row, std::size_t column) const {
        return vertices_[index(row, column)].unknown;
    }

    constexpr const PropagationStats& stats() const { return stats_; }
    constexpr const Board& board() const { return board_; }
    constexpr std::size_t height() const { return board_.height; }
    constexpr std::size_t width() const { return board_.width; }

private:
    static constexpr std::size_t noTile = std::numeric_limits<std::size_t>::max();

    struct Vertex {
        DirectionMask connected = 0; // directions of connected edges
        DirectionMask unknown = 0;   // directions of undecided edges
        bool queued = false;
    };

    constexpr std::size_t index(std::size_t row, std::size_t column) const {
        if (row >= board_.height || column >= board_.width) {
            throw std::out_of_range("tile outside the board");
        }
        return row * board_.width + column;
    }

    constexpr std::size_t neighbor(std::size_t tile, DirectionMask direction) const {
        const std::size_t row = tile / board_.width;
        const std::size_t column = tile % board_.width;
        switch (direction) {
        case north: return row > 0 ? tile - board_.width : noTile;
        case east: return column + 1 < board_.width ? tile + 1 : noTile;
        case south: return row + 1 < board_.height ? tile + board_.width : noTile;
        case west: return column > 0 ? tile - 1 : noTile;
        default: return noTile;
        }
    }

    // Edge 2t joins tile t and its east neighbor, edge 2t + 1 tile t and its south neighbor, so
    // both endpoints share one state. Precondition: the neighbor exists.
    constexpr std::size_t edgeIndex(std::size_t tile, DirectionMask direction) const {
        switch (direction) {
        case east: return 2 * tile;
        case south: return 2 * tile + 1;
        case west: return 2 * (tile - 1);
        default: return 2 * (tile - board_.width) + 1; // north
        }
    }

    [[noreturn]] void fail(std::size_t tile, const char* reason) const {
        detail::contradiction(tile / board_.width, tile % board_.width, reason);
    }

    constexpr void enqueue(std::size_t tile) {
        if (!vertices_[tile].queued) {
            vertices_[tile].queued = true;
            queue_.push_back(tile);
            ++stats_.queuePushes;
        }
    }

    constexpr void record(std::size_t tile, DirectionMask direction, EdgeState state) {
        Vertex& vertex = vertices_[tile];
        vertex.unknown = static_cast<DirectionMask>(vertex.unknown & ~direction);
        if (state == EdgeState::connected) {
            vertex.connected |= direction;
        }
    }

    // Decides an edge for both endpoints at once (so connections are reciprocal by construction)
    // and queues the neighbor. Returns false if the edge already had this state.
    constexpr bool decide(std::size_t tile, DirectionMask direction, EdgeState state) {
        EdgeState& edge = edges_[edgeIndex(tile, direction)];
        if (edge == state) {
            return false;
        }
        if (edge != EdgeState::unknown) {
            fail(tile, "original traces disagree about a connection");
        }
        edge = state;
        const std::size_t other = neighbor(tile, direction);
        record(tile, direction, state);
        record(other, opposite(direction), state);
        enqueue(other);
        return true;
    }

    // The tile being settled is not queued again: afterwards it has two connections and no unknown edge.
    constexpr void settle(std::size_t tile) {
        const Vertex vertex = vertices_[tile];
        const int connected = std::popcount(vertex.connected);
        const int unknown = std::popcount(vertex.unknown);
        if (connected > 2) {
            fail(tile, "more than two connections");
        }
        if (connected + unknown < 2) {
            fail(tile, "fewer than two possible connections");
        }
        if (unknown == 0 || (connected < 2 && connected + unknown > 2)) {
            return;
        }
        const EdgeState forced = connected == 2 ? EdgeState::disconnected : EdgeState::connected;
        for (const DirectionMask direction : allDirections) {
            if ((vertex.unknown & direction) != 0) {
                decide(tile, direction, forced);
                ++(forced == EdgeState::connected ? stats_.deducedConnected : stats_.deducedDisconnected);
            }
        }
    }

    Board board_;
    std::vector<EdgeState> edges_;
    std::vector<Vertex> vertices_;
    std::vector<std::size_t> queue_; // FIFO: pending tiles are queue_[head_..]
    std::size_t head_ = 0;
    PropagationStats stats_;
};

// ---- Reconstruction and scoring ----

constexpr Board repair(const Board& board) {
    TraceNetwork network(board);
    network.propagate();
    return network.reconstruct();
}

// 1 + row + 1000 * column (zero-based), overflow-checked.
constexpr std::uint64_t positionFactor(std::uint64_t row, std::uint64_t column) {
    return detail::checkedAdd(detail::checkedAdd(1, row), detail::checkedMultiply(1000, column));
}

// Base cost times position factor for a trace; 0 for unknown traces and obstructions.
constexpr std::uint64_t tileTime(Tile tile, std::uint64_t row, std::uint64_t column) {
    const Shape* shape = tile.shape();
    return shape == nullptr ? 0 : detail::checkedMultiply(shape->cost, positionFactor(row, column));
}

constexpr std::uint64_t printTime(const Board& board) {
    detail::checkDimensions(board);
    std::uint64_t total = 0;
    for (std::size_t row = 0; row < board.height; ++row) {
        for (std::size_t column = 0; column < board.width; ++column) {
            total = detail::checkedAdd(total, tileTime(board.at(row, column), row, column));
        }
    }
    return total;
}

constexpr std::uint64_t part1(const Board& board) { return printTime(repair(board)); }

// ---- Part 2: one closed circuit through every open tile ----
//
// Every open tile must now be a trace, and together they must form a single closed circuit. With
// all degrees exactly 2, the connected edges always form vertex-disjoint paths and cycles. A cycle
// can never be extended (its tiles already have two connections), so a cycle that misses an open
// tile can never be part of the single circuit. Hence:
//   * connected edges closing a cycle through fewer than all open tiles: contradiction;
//   * an unknown edge whose endpoints already share a component would close such a cycle unless
//     that component contains every open tile, so it is disconnected (premature-cycle rule).
// The edge closing the final circuit (its component holds every open tile) stays allowed.
// Each round rebuilds the components of the connected edges in a disjoint-set forest, disconnects
// every premature-cycle edge and reruns the local propagation; rounds stop when none is found.
// Deductions only exclude impossible boards, so if every edge ends up decided, the result is the
// only possible circuit. Otherwise the board is reported as unresolved: this is not a complete
// Hamiltonian-cycle solver, and an unresolved board may still be ambiguous or impossible.

// Union by size with path compression.
class DisjointSets {
public:
    explicit constexpr DisjointSets(std::size_t count) : parent_(count), size_(count, 1) {
        for (std::size_t element = 0; element < count; ++element) {
            parent_[element] = element;
        }
    }

    constexpr std::size_t find(std::size_t element) {
        ++finds_;
        std::size_t root = element;
        while (parent_[root] != root) {
            root = parent_[root];
        }
        while (parent_[element] != root) {
            const std::size_t next = parent_[element];
            parent_[element] = root;
            element = next;
        }
        return root;
    }

    // Returns false if both elements already were in the same set.
    constexpr bool unite(std::size_t a, std::size_t b) {
        a = find(a);
        b = find(b);
        if (a == b) {
            return false;
        }
        if (size_[a] < size_[b]) {
            std::swap(a, b);
        }
        parent_[b] = a;
        size_[a] += size_[b];
        ++unions_;
        return true;
    }

    constexpr std::size_t sizeOf(std::size_t element) { return size_[find(element)]; }
    constexpr std::size_t finds() const { return finds_; }
    constexpr std::size_t unions() const { return unions_; }

private:
    std::vector<std::size_t> parent_;
    std::vector<std::size_t> size_;
    std::size_t finds_ = 0;
    std::size_t unions_ = 0;
};

struct CircuitStats {
    std::size_t traceTiles = 0;     // open tiles, all of which must become traces
    std::size_t rounds = 0;         // component rebuilds, each followed by a scan of the unknown edges
    std::size_t forbiddenEdges = 0; // disconnected by the premature-cycle rule
    std::size_t finds = 0;
    std::size_t unions = 0;
    std::size_t circuitLength = 0;  // tiles on the validated circuit; 0 unless complete
};

enum class CircuitStatus { complete, unresolved };

struct CircuitCheck {
    std::size_t length = 0;
    std::uint64_t printTime = 0; // summed along the circuit
};

struct CircuitSolution {
    CircuitStatus status = CircuitStatus::unresolved;
    Board board; // the complete circuit, or every deduction made
    PropagationStats propagation;
    CircuitStats circuit;
    CircuitCheck certificate; // from validateCircuit, when complete
};

// The deductions stopped before every tile was known (the board may be ambiguous or impossible).
class Unresolved : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

namespace detail {

[[noreturn]] inline void invalidCircuit(const char* reason) {
    throw std::logic_error(std::string("invalid circuit: ") + reason);
}

[[noreturn]] inline void unresolved(std::size_t tiles) {
    throw Unresolved("no unique circuit could be deduced: " + std::to_string(tiles) +
                     " tiles remain undetermined");
}

} // namespace detail

// Certifies a repaired board from its tiles alone, independently of the solver: same dimensions,
// obstructions and original traces unchanged, no unknown tile left, every connection stays on the
// board, avoids obstructions and is reciprocated, and following the connections from one trace
// visits every trace exactly once before returning. Throws std::logic_error otherwise.
constexpr CircuitCheck validateCircuit(const Board& original, const Board& repaired) {
    detail::checkDimensions(original);
    detail::checkDimensions(repaired);
    if (original.height != repaired.height || original.width != repaired.width) {
        detail::invalidCircuit("the board dimensions changed");
    }
    const std::size_t width = repaired.width;
    std::size_t traces = 0;
    std::size_t start = 0;
    for (std::size_t tile = 0; tile < repaired.tiles.size(); ++tile) {
        const Tile before = original.tiles[tile];
        const Tile after = repaired.tiles[tile];
        if (before.isObstruction() != after.isObstruction()) {
            detail::invalidCircuit("an obstruction changed");
        }
        if (before.isTrace() && before != after) {
            detail::invalidCircuit("an original trace changed");
        }
        if (after.isUnknown()) {
            detail::invalidCircuit("an unknown trace remains");
        }
        if (after.isTrace()) {
            if (std::popcount(after.directions()) != 2) {
                detail::invalidCircuit("a trace does not connect exactly two directions");
            }
            if (traces++ == 0) {
                start = tile;
            }
        }
    }
    if (traces == 0) {
        detail::invalidCircuit("there are no traces");
    }

    // The tile a connection leads to, after checking that it is valid and reciprocated.
    auto follow = [&](std::size_t tile, DirectionMask direction) {
        const std::size_t row = tile / width;
        const std::size_t column = tile % width;
        std::size_t next = 0;
        if (direction == north && row > 0) {
            next = tile - width;
        } else if (direction == south && row + 1 < repaired.height) {
            next = tile + width;
        } else if (direction == west && column > 0) {
            next = tile - 1;
        } else if (direction == east && column + 1 < width) {
            next = tile + 1;
        } else {
            detail::invalidCircuit("a connection leaves the board");
        }
        if (repaired.tiles[next].isObstruction()) {
            detail::invalidCircuit("a connection enters an obstruction");
        }
        if ((repaired.tiles[next].directions() & opposite(direction)) == 0) {
            detail::invalidCircuit("a connection is not reciprocated");
        }
        return next;
    };
    for (std::size_t tile = 0; tile < repaired.tiles.size(); ++tile) {
        for (const DirectionMask direction : allDirections) {
            if ((repaired.tiles[tile].directions() & direction) != 0) {
                (void)follow(tile, direction);
            }
        }
    }

    CircuitCheck check;
    std::vector<std::uint8_t> visited(repaired.tiles.size(), 0);
    std::size_t tile = start;
    DirectionMask arrival = 0; // direction back to the previous tile
    do {
        if (visited[tile] != 0) {
            detail::invalidCircuit("the circuit revisits a tile before closing");
        }
        visited[tile] = 1;
        ++check.length;
        check.printTime = detail::checkedAdd(check.printTime, tileTime(repaired.tiles[tile], tile / width, tile % width));
        const DirectionMask directions = repaired.tiles[tile].directions();
        const auto leave = static_cast<DirectionMask>(arrival == 0 ? directions & -directions : directions & ~arrival);
        tile = follow(tile, leave);
        arrival = opposite(leave);
    } while (tile != start);
    if (check.length != traces) {
        detail::invalidCircuit("the traces form more than one circuit");
    }
    return check;
}

// The premature-cycle rule, kept apart from the local rules. Components of the connected edges
// live in a disjoint-set forest over compact indices of the open tiles, so obstructions are never
// members and component sizes count trace tiles only. The rule needs no local fixed point.
class CycleRule {
public:
    explicit constexpr CycleRule(const Board& board)
        : height_(board.height), width_(board.width), vertexOf_(board.tiles.size(), noVertex) {
        for (std::size_t tile = 0; tile < board.tiles.size(); ++tile) {
            if (!board.tiles[tile].isObstruction()) {
                vertexOf_[tile] = traceTiles_++;
            }
        }
    }

    constexpr std::size_t traceTiles() const { return traceTiles_; }

    // One round on the current edge states: throws Contradiction if connected edges already close
    // a cycle that misses an open tile; otherwise disconnects every unknown edge whose endpoints
    // share a component that misses an open tile (the edge closing a component of all open tiles
    // stays allowed; at a local fixed point it is already connected, because each end of a path
    // through every open tile has no other option left). Returns the number of edges disconnected.
    constexpr std::size_t apply(TraceNetwork& network, CircuitStats& stats) const {
        DisjointSets components(traceTiles_);
        forEachEdge(network, EdgeState::connected, EdgeState::connected,
                    [&](std::size_t row, std::size_t column, DirectionMask, std::size_t a, std::size_t b) {
                        if (!components.unite(a, b) && components.sizeOf(a) < traceTiles_) {
                            detail::contradiction(row, column, "connected traces close a circuit that misses other tiles");
                        }
                    });
        std::size_t forbidden = 0;
        forEachEdge(network, EdgeState::unknown, EdgeState::unknown,
                    [&](std::size_t row, std::size_t column, DirectionMask direction, std::size_t a, std::size_t b) {
                        if (components.find(a) == components.find(b) && components.sizeOf(a) < traceTiles_) {
                            network.disconnect(row, column, direction);
                            ++forbidden;
                        }
                    });
        stats.forbiddenEdges += forbidden;
        stats.finds += components.finds();
        stats.unions += components.unions();
        return forbidden;
    }

    // Whether the connected and unknown edges can still join every open tile into one component.
    constexpr bool joinable(const TraceNetwork& network) const {
        DisjointSets reachable(traceTiles_);
        forEachEdge(network, EdgeState::connected, EdgeState::unknown,
                    [&](std::size_t, std::size_t, DirectionMask, std::size_t a, std::size_t b) { reachable.unite(a, b); });
        return traceTiles_ == 0 || reachable.sizeOf(0) == traceTiles_;
    }

private:
    static constexpr std::size_t noVertex = std::numeric_limits<std::size_t>::max();

    // Calls visit(row, column, direction, a, b) for every potential edge (east or south of an open
    // tile) in one of the two given states; a and b are the endpoints' vertices.
    template <class Visit>
    constexpr void forEachEdge(const TraceNetwork& network, EdgeState first, EdgeState second, Visit&& visit) const {
        for (std::size_t row = 0; row < height_; ++row) {
            for (std::size_t column = 0; column < width_; ++column) {
                const std::size_t a = vertexOf_[row * width_ + column];
                if (a == noVertex) {
                    continue;
                }
                for (const DirectionMask direction : {east, south}) {
                    const EdgeState state = network.edge(row, column, direction);
                    if (state == first || state == second) {
                        const std::size_t other = direction == east ? row * width_ + column + 1 : (row + 1) * width_ + column;
                        visit(row, column, direction, a, vertexOf_[other]);
                    }
                }
            }
        }
    }

    std::size_t height_;
    std::size_t width_;
    std::vector<std::size_t> vertexOf_;
    std::size_t traceTiles_ = 0;
};

// Alternates local propagation (Part 1) to a fixed point with one round of the premature-cycle
// rule until the rule disconnects nothing. Throws Contradiction if no single circuit exists;
// returns an unresolved solution if the deductions stop before every edge is decided.
constexpr CircuitSolution solveCircuit(const Board& board) {
    TraceNetwork network(board);
    const CycleRule rule(board);
    CircuitSolution solution;
    CircuitStats& stats = solution.circuit;
    stats.traceTiles = rule.traceTiles();
    if (stats.traceTiles == 0) {
        throw Contradiction("the board has no tiles for a circuit");
    }
    do {
        network.propagate();
        ++stats.rounds;
    } while (rule.apply(network, stats) > 0);

    solution.board = network.reconstruct();
    solution.propagation = network.stats();
    if (solution.propagation.unknownEdges() == 0) {
        solution.status = CircuitStatus::complete;
        solution.certificate = validateCircuit(board, solution.board);
        stats.circuitLength = solution.certificate.length;
        return solution;
    }
    // Unresolved; certainly impossible if the edges still allowed cannot join every open tile.
    if (!rule.joinable(network)) {
        throw Contradiction("the open tiles cannot all be joined into one circuit");
    }
    return solution;
}

// Throws Contradiction if no single circuit exists, Unresolved if it cannot be deduced.
constexpr std::uint64_t part2(const Board& board) {
    const CircuitSolution solution = solveCircuit(board);
    if (solution.status != CircuitStatus::complete) {
        std::size_t unknown = 0;
        for (const Tile tile : solution.board.tiles) {
            unknown += tile.isUnknown() ? 1 : 0;
        }
        detail::unresolved(unknown);
    }
    const std::uint64_t total = printTime(solution.board);
    if (total != solution.certificate.printTime) {
        throw std::logic_error("the print times of the validated circuit disagree");
    }
    return total;
}

} // namespace day09
