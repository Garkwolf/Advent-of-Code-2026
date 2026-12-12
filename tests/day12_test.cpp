#include "day12.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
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

using day12::Coordinate;
using day12::Distance;
using day12::Portal;
using day12::RoomId;
using day12::Side;
using day12::Summary;
using day12::Workshop;

constexpr Distance inf = day12::unreachable;

const std::string example = "Room \"T\":\n\n"
                            "92tt9\n2929t\nTTt2T\nttt29\n99t9t\n\n"
                            "##.##\n##..#\n..#..\n#...#\n##.##\n\n"
                            "Room \"t\":\n\n"
                            "t9tt9\n9t2tt\nt9t9t\ntt22t\n9tt29\n\n"
                            "##.##\n##..#\n..#..\n#..##\n##.##\n\n"
                            "Room \"9\":\n\n"
                            "92229\nttt9t\nt2ttt\nt9t29\n9tt9t\n\n"
                            "##.##\n###.#\n..#..\n#.###\n##.##\n\n"
                            "Room \"2\":\n\n"
                            "92299\n222t2\n222t2\n9t222\n29229\n\n"
                            "##.##\n#..##\n..#..\n##..#\n##.##\n";

// ---- Independent reference: explicit expansion + grid BFS (no summaries, no composition) ----

struct Grid {
    std::size_t side = 0;
    std::vector<std::uint8_t> cells; // 1 = walkable
};

// Deploys `room` at `depth` cell by cell: walks the template hierarchy down to the mundane layout.
Grid expandRoom(const Workshop& workshop, RoomId room, unsigned depth) {
    const std::size_t b = workshop.templateSide;
    const std::size_t m = workshop.floorSide;
    std::size_t side = m;
    for (unsigned level = 0; level < depth; ++level) {
        side *= b;
    }
    Grid grid{side, std::vector<std::uint8_t>(side * side)};
    for (std::size_t row = 0; row < side; ++row) {
        for (std::size_t column = 0; column < side; ++column) {
            RoomId current = room;
            std::size_t r = row;
            std::size_t c = column;
            std::size_t size = side;
            for (unsigned level = depth; level > 0; --level) {
                const std::size_t child = size / b;
                current = workshop.templateOf(current)[(r / child) * b + c / child];
                r %= child;
                c %= child;
                size = child;
            }
            grid.cells[row * side + column] = workshop.floorOf(current)[r * m + c];
        }
    }
    return grid;
}

std::vector<Distance> gridBfs(const Grid& grid, const std::vector<std::size_t>& sources) {
    const std::size_t n = grid.side;
    std::vector<Distance> distance(grid.cells.size(), inf);
    std::vector<std::size_t> queue;
    for (const std::size_t source : sources) {
        if (distance[source] == inf) {
            distance[source] = 0;
            queue.push_back(source);
        }
    }
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const std::size_t cell = queue[head];
        const std::size_t row = cell / n;
        const std::size_t column = cell % n;
        const std::size_t neighbors[4] = {row > 0 ? cell - n : cell, row + 1 < n ? cell + n : cell,
                                          column > 0 ? cell - 1 : cell, column + 1 < n ? cell + 1 : cell};
        for (const std::size_t next : neighbors) {
            if (next != cell && grid.cells[next] != 0 && distance[next] == inf) {
                distance[next] = distance[cell] + 1;
                queue.push_back(next);
            }
        }
    }
    return distance;
}

// Multi-source BFS from every walkable cell of the leftmost column; nearest rightmost cell.
std::optional<Distance> referenceCrossing(const Grid& grid) {
    const std::size_t n = grid.side;
    std::vector<std::size_t> sources;
    for (std::size_t row = 0; row < n; ++row) {
        if (grid.cells[row * n] != 0) {
            sources.push_back(row * n);
        }
    }
    const std::vector<Distance> distance = gridBfs(grid, sources);
    Distance best = inf;
    for (std::size_t row = 0; row < n; ++row) {
        best = std::min(best, distance[row * n + n - 1]);
    }
    return best == inf ? std::nullopt : std::optional<Distance>(best);
}

std::size_t boundaryCell(Side side, Coordinate offset, std::size_t n) {
    switch (side) {
    case Side::north: return static_cast<std::size_t>(offset);
    case Side::south: return (n - 1) * n + static_cast<std::size_t>(offset);
    case Side::west: return static_cast<std::size_t>(offset) * n;
    case Side::east: return static_cast<std::size_t>(offset) * n + n - 1;
    }
    return 0;
}

// The summary the definition prescribes, computed on the explicit grid: every (side, walkable
// boundary cell) pair whose grid component holds at least two such pairs, with BFS distances.
Summary referenceSummary(const Grid& grid) {
    const std::size_t n = grid.side;
    std::vector<Portal> all;
    for (const Side side : {Side::north, Side::east, Side::south, Side::west}) {
        for (std::size_t offset = 0; offset < n; ++offset) {
            if (grid.cells[boundaryCell(side, offset, n)] != 0) {
                all.push_back({side, offset});
            }
        }
    }
    std::vector<std::vector<Distance>> rows;
    for (const Portal& portal : all) {
        rows.push_back(gridBfs(grid, {boundaryCell(portal.side, portal.offset, n)}));
    }
    Summary summary;
    summary.side = n;
    std::vector<std::size_t> kept;
    for (std::size_t i = 0; i < all.size(); ++i) {
        std::size_t reachable = 0;
        for (const Portal& other : all) {
            reachable += rows[i][boundaryCell(other.side, other.offset, n)] != inf;
        }
        if (reachable >= 2) {
            kept.push_back(i);
            summary.portals.push_back(all[i]);
        }
    }
    for (const std::size_t i : kept) {
        for (const std::size_t j : kept) {
            summary.distances.push_back(rows[i][boundaryCell(all[j].side, all[j].offset, n)]);
        }
    }
    return summary;
}

// ---- Helpers ----

std::vector<std::uint8_t> floorOf(std::initializer_list<std::string_view> rows) {
    std::vector<std::uint8_t> floor;
    for (const std::string_view row : rows) {
        for (const char cell : row) {
            floor.push_back(cell == '.' ? 1 : 0);
        }
    }
    return floor;
}

Summary floorSummary(std::initializer_list<std::string_view> rows) {
    return day12::summarizeFloor(floorOf(rows), rows.size());
}

Summary makeSummary(Coordinate side, std::vector<Portal> portals, std::vector<Distance> distances) {
    Summary summary;
    summary.side = side;
    summary.portals = std::move(portals);
    summary.distances = std::move(distances);
    return summary;
}

std::string withCrlf(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (c == '\n') out += '\r';
        out += c;
    }
    return out;
}

// Five-cell rooms with doorways at offset 2 on every side.
constexpr std::initializer_list<std::string_view> openRoom = {"##.##", "#...#", ".....", "#...#", "##.##"};
// {west, south} and {north, east} are separate components (the example's room "t").
constexpr std::initializer_list<std::string_view> splitRoom = {"##.##", "##..#", "..#..", "#..##", "##.##"};
// Every doorway is a dead end.
constexpr std::initializer_list<std::string_view> deadRoom = {"##.##", "#####", ".###.", "#####", "##.##"};

const Portal n2{Side::north, 2};
const Portal e2{Side::east, 2};
const Portal s2{Side::south, 2};
const Portal w2{Side::west, 2};

// ---- Tests ----

void testExample() {
    const Workshop workshop = day12::parseWorkshop(example);
    CHECK(workshop.roomCount() == 4);
    CHECK(workshop.templateSide == 5 && workshop.floorSide == 5);
    CHECK(workshop.names[workshop.root] == 'T');

    CHECK(day12::shortestCrossing(workshop, 1) == 40);
    CHECK(day12::shortestCrossing(workshop, 9) == 19472200);
    CHECK(day12::part1(workshop) == 19472200);
    CHECK(day12::shortestCrossing(workshop, 0) == 6);
    CHECK(day12::shortestCrossing(workshop, 4) == 6006);

    const std::vector<Summary> depth9 = day12::summarize(workshop, 9);
    CHECK(depth9[workshop.root].side == 9765625);

    // Production equals the explicit grid at every depth whose map fits comfortably in memory.
    for (unsigned depth = 0; depth <= 3; ++depth) {
        const Grid grid = expandRoom(workshop, workshop.root, depth);
        CHECK(day12::shortestCrossing(workshop, depth) == referenceCrossing(grid));
    }
    CHECK(expandRoom(workshop, workshop.root, 1).side == 25);
    CHECK(referenceCrossing(expandRoom(workshop, workshop.root, 1)) == 40);

    // Complete summaries of every room against the explicit grids.
    for (unsigned depth = 0; depth <= 2; ++depth) {
        const std::vector<Summary> summaries = day12::summarize(workshop, depth);
        for (RoomId room = 0; room < workshop.roomCount(); ++room) {
            CHECK(summaries[room] == referenceSummary(expandRoom(workshop, room, depth)));
        }
    }

    // The example keeps at most the four side centers at every depth (verified, not assumed).
    std::vector<day12::DepthStatistics> statistics;
    for (unsigned depth = 0; depth <= 9; ++depth) {
        for (const Summary& summary : day12::summarize(workshop, depth, {}, &statistics)) {
            CHECK(summary.size() <= 4);
            for (const Portal& portal : summary.portals) {
                CHECK(portal.offset == (summary.side - 1) / 2);
            }
        }
    }
    CHECK(statistics.size() == 10);
    CHECK(statistics[0].shortestPathRuns == statistics[0].totalPortals);
    CHECK(statistics[9].maxVertices <= 4 * 25);
}

void testSingleRoom() {
    const Summary open = floorSummary(openRoom);
    CHECK(open.side == 5);
    CHECK(open.portals == (std::vector<Portal>{n2, e2, s2, w2}));
    for (std::size_t i = 0; i < 4; ++i) {
        for (std::size_t j = 0; j < 4; ++j) {
            CHECK(open.distance(i, j) == (i == j ? 0 : 4));
        }
    }
    CHECK(day12::crossingDistance(open) == 4);

    // A detour: north to south goes around the wall in the middle row; west is a dead end.
    const Summary detour = floorSummary({"#.###", "#...#", ".##..", "#...#", "#.###"});
    CHECK(detour.portals == (std::vector<Portal>{{Side::north, 1}, e2, {Side::south, 1}}));
    CHECK(detour.distances == (std::vector<Distance>{0, 5, 8, 5, 0, 5, 8, 5, 0}));
    CHECK(!day12::crossingDistance(detour));
}

void testConnectivity() {
    // Horizontal only: north is a dead end; west, east and south meet.
    const Summary horizontal = floorSummary({"##.##", "#####", ".....", "##.##", "##.##"});
    CHECK(horizontal.portals == (std::vector<Portal>{e2, s2, w2}));
    CHECK(horizontal.distances == (std::vector<Distance>{0, 4, 4, 4, 0, 4, 4, 4, 0}));
    CHECK(day12::crossingDistance(horizontal) == 4);

    // Vertical only: west and east are isolated, so nothing crosses.
    const Summary vertical = floorSummary({"##.##", "##.##", ".#.#.", "##.##", "##.##"});
    CHECK(vertical.portals == (std::vector<Portal>{n2, s2}));
    CHECK(vertical.distances == (std::vector<Distance>{0, 4, 4, 0}));
    CHECK(!day12::crossingDistance(vertical));

    // Two groups, each useful on its own: {north, west} and {east, south}.
    const Summary twoGroups = floorSummary({"##.##", "...##", "#####", "##...", "##.##"});
    CHECK(twoGroups.portals == (std::vector<Portal>{n2, {Side::east, 3}, s2, {Side::west, 1}}));
    CHECK(twoGroups.distances == (std::vector<Distance>{0, inf, inf, 3, inf, 0, 3, inf, inf, 3, 0, inf, 3, inf, inf, 0}));
    CHECK(!day12::crossingDistance(twoGroups));

    // Completely disconnected doorways.
    const Summary dead = floorSummary(deadRoom);
    CHECK(dead.size() == 0 && dead.distances.empty() && dead.side == 5);
    CHECK(!day12::crossingDistance(dead));

    // A walkable corner is two portals (it touches two neighbors) even when it is isolated.
    const Summary corner = floorSummary({".##", "#..", "#.#"});
    CHECK(corner.portals == (std::vector<Portal>{{Side::north, 0}, {Side::east, 1}, {Side::south, 1}, {Side::west, 0}}));
    CHECK(corner.distances == (std::vector<Distance>{0, inf, inf, 0, inf, 0, 2, inf, inf, 2, 0, inf, 0, inf, inf, 0}));

    // A single cell is a doorway on all four walls.
    const Summary cell = floorSummary({"."});
    CHECK(cell.size() == 4);
    CHECK(cell.distances == std::vector<Distance>(16, 0));
    CHECK(day12::crossingDistance(cell) == 0);
}

void testComposition() {
    // Children by id: 0 open, 1 split, 2 dead, 3 west-south, 4 north-west.
    const std::vector<Summary> children = {
        floorSummary(openRoom),
        floorSummary(splitRoom),
        floorSummary(deadRoom),
        floorSummary({"##.##", "#####", "...#.", "##.##", "##.##"}),
        floorSummary({"##.##", "##.##", "...#.", "#####", "##.##"}),
    };
    CHECK(children[1].portals == (std::vector<Portal>{n2, e2, s2, w2}));
    CHECK(children[3].portals == (std::vector<Portal>{s2, w2}));
    CHECK(children[4].portals == (std::vector<Portal>{n2, w2}));

    // [split open / open open]: the split child's west and north are disconnected inside it, so
    // the route between them leaves it, circles through its three neighbors and re-enters.
    day12::DepthStatistics statistics;
    const Summary loop = day12::composeBlock(std::vector<RoomId>{1, 0, 0, 0}, 2, children, 5, {}, &statistics);
    CHECK(loop.side == 10);
    const Portal n7{Side::north, 7};
    const Portal e7{Side::east, 7};
    const Portal s7{Side::south, 7};
    const Portal w7{Side::west, 7};
    CHECK(loop.portals == (std::vector<Portal>{n2, n7, e2, e7, s2, s7, w2, w7}));
    const auto at = [&](Portal from, Portal to) {
        const auto index = [&](Portal p) {
            return static_cast<std::size_t>(std::find(loop.portals.begin(), loop.portals.end(), p) - loop.portals.begin());
        };
        return loop.distance(index(from), index(to));
    };
    CHECK(at(w2, n2) == 24); // four children, four boundary crossings: 4 * (4 + 1) + 4
    CHECK(at(n2, w2) == 24);
    CHECK(at(w2, n7) == 19);
    CHECK(at(w2, w7) == 9); // two portals on the same side
    CHECK(at(n2, e2) == 9); // split child north to east, then across its east neighbor
    CHECK(at(w7, e7) == 9);
    CHECK(at(w2, e2) == 19);
    CHECK(at(w7, e2) == 14);
    // Several starts and ends; the best pair is neither the first one nor the side centers.
    CHECK(day12::crossingDistance(loop) == 9);
    CHECK(statistics.maxVertices == 16);
    CHECK(statistics.maxEdges == 3 * 12 + 4 + 2 * 4);
    CHECK(statistics.maxCandidates == 8 && statistics.shortestPathRuns == 8);

    // A component whose only outer portals are on one side is still a shortcut.
    const Summary sameSide = day12::composeBlock(std::vector<RoomId>{3, 2, 4, 2}, 2, children, 5);
    CHECK(sameSide == makeSummary(10, {w2, w7}, {0, 9, 9, 0}));

    // Outer doorways that are useful inside their child but lead nowhere in the block.
    day12::DepthStatistics deadEnds;
    const Summary blocked = day12::composeBlock(std::vector<RoomId>{1, 2, 2, 2}, 2, children, 5, {}, &deadEnds);
    CHECK(blocked == makeSummary(10, {}, {}));
    CHECK(deadEnds.maxCandidates == 2);

    // Doorways at different offsets never meet: an east doorway at row 1 next to a west doorway
    // at row 3 is a wall; aligned rows connect with exactly one step.
    // [row2 row3 / row3 row2]: only the bottom-left child's west and south doorways remain.
    const std::vector<Summary> offsets = {
        floorSummary({"#.###", "#####", ".....", "#####", "#.###"}), // west 2 - east 2
        floorSummary({"#.###", "#####", "#####", ".....", "###.#"}), // west 3 - east 3 - south 3
    };
    CHECK(offsets[0].portals == (std::vector<Portal>{e2, w2}));
    CHECK(offsets[1].portals == (std::vector<Portal>{{Side::east, 3}, {Side::south, 3}, {Side::west, 3}}));
    const Summary aligned = day12::composeBlock(std::vector<RoomId>{0, 0, 0, 0}, 2, offsets, 5);
    CHECK(day12::crossingDistance(aligned) == 9);
    const Summary misaligned = day12::composeBlock(std::vector<RoomId>{0, 1, 1, 0}, 2, offsets, 5);
    CHECK(misaligned == makeSummary(10, {{Side::south, 3}, {Side::west, 8}}, {0, 4, 4, 0}));
    CHECK(!day12::crossingDistance(misaligned));

    // Children must all have the previous depth's side.
    std::vector<Summary> mixed = children;
    mixed[2] = day12::composeBlock(std::vector<RoomId>{0, 0, 0, 0}, 2, children, 5);
    CHECK_THROWS(std::logic_error, day12::composeBlock(std::vector<RoomId>{0, 2, 0, 0}, 2, mixed, 5));
    CHECK_THROWS(std::invalid_argument, day12::composeBlock(std::vector<RoomId>{0, 0, 0}, 2, children, 5));
    CHECK_THROWS(std::invalid_argument, day12::composeBlock(std::vector<RoomId>{0, 0, 0, 9}, 2, children, 5));
}

void testRoomSystems() {
    // Case-sensitive identifiers with letters and digits; T refers to itself and to t, which
    // refers back to T (mutual recursion); 2 is never used by T's expansion at depth 1.
    const std::string text = "Room \"T\":\n\nTt\n9T\n\n#.#\n...\n#.#\n\n"
                             "Room \"t\":\n\nT2\ntt\n\n#.#\n.#.\n#.#\n\n"
                             "Room \"9\":\n\n99\n99\n\n.##\n#..\n#.#\n\n"
                             "Room \"2\":\n\nT9\n2t\n\n##.\n..#\n#.#\n";
    const Workshop workshop = day12::parseWorkshop(text);
    CHECK(workshop.roomCount() == 4);
    CHECK(workshop.names == (std::vector<char>{'T', 't', '9', '2'}));
    CHECK(workshop.root == 0);
    for (unsigned depth = 0; depth <= 4; ++depth) {
        const std::vector<Summary> summaries = day12::summarize(workshop, depth);
        for (RoomId room = 0; room < workshop.roomCount(); ++room) {
            const Grid grid = expandRoom(workshop, room, depth);
            CHECK(summaries[room] == referenceSummary(grid));
        }
        CHECK(day12::shortestCrossing(workshop, depth) ==
              referenceCrossing(expandRoom(workshop, workshop.root, depth)));
    }
    CHECK(day12::shortestCrossing(workshop, 0) == 2);

    // A one-cell room is open on every side: depth d is a fully open 3^d square.
    const Workshop open = day12::parseWorkshop("Room \"T\":\n\nTTT\nTTT\nTTT\n\n.\n");
    CHECK(day12::shortestCrossing(open, 0) == 0);
    CHECK(day12::shortestCrossing(open, 1) == 2);
    CHECK(day12::shortestCrossing(open, 3) == 26);
    CHECK(day12::summarize(open, 2)[0].size() == 4 * 9);

    // Self-referencing room whose single child keeps it unchanged except for the side length.
    const Workshop self = day12::parseWorkshop("Room \"T\":\n\nT\n\n##.##\n#...#\n.....\n#...#\n##.##\n");
    for (unsigned depth = 0; depth <= 20; ++depth) {
        CHECK(day12::shortestCrossing(self, depth) == 4);
    }

    // Unreachable at every depth: west and east doorways are isolated in every room.
    const Workshop blocked =
        day12::parseWorkshop("Room \"T\":\n\nTT\nTT\n\n##.##\n##.##\n.#.#.\n##.##\n##.##\n");
    for (unsigned depth = 0; depth <= 3; ++depth) {
        CHECK(!day12::shortestCrossing(blocked, depth));
        CHECK(!referenceCrossing(expandRoom(blocked, blocked.root, depth)));
    }
}

void testNumericBoundaries() {
    // Side lengths: 5 * 5^26 = 5^27 fits in 64 bits, 5^28 does not.
    const Workshop workshop = day12::parseWorkshop(example);
    CHECK(day12::sideAtDepth(5, 5, 26) == 7450580596923828125u);
    CHECK_THROWS(std::overflow_error, day12::shortestCrossing(workshop, 27));
    CHECK_THROWS(std::overflow_error, day12::summarize(workshop, 1000));

    // A plus-shaped block keeps four central portals at every depth; all distances are side - 1.
    const Workshop plus = day12::parseWorkshop("Room \"T\":\n\nXTX\nTTT\nXTX\n\n#.#\n...\n#.#\n\n"
                                               "Room \"X\":\n\nXXX\nXXX\nXXX\n\n#.#\n.#.\n#.#\n");
    const Coordinate side39 = 12157665459056928801u; // 3^40
    CHECK(day12::sideAtDepth(3, 3, 39) == side39);
    std::vector<day12::DepthStatistics> statistics;
    const std::vector<Summary> deep = day12::summarize(plus, 39, {}, &statistics);
    CHECK(deep[0].side == side39);
    CHECK(deep[0].portals == (std::vector<Portal>{{Side::north, side39 / 2},
                                                  {Side::east, side39 / 2},
                                                  {Side::south, side39 / 2},
                                                  {Side::west, side39 / 2}}));
    CHECK(deep[0].distances == (std::vector<Distance>{0, side39 - 1, side39 - 1, side39 - 1, side39 - 1, 0,
                                                      side39 - 1, side39 - 1, side39 - 1, side39 - 1, 0,
                                                      side39 - 1, side39 - 1, side39 - 1, side39 - 1, 0}));
    CHECK(deep[1].size() == 0);
    CHECK(day12::shortestCrossing(plus, 39) == side39 - 1);
    CHECK(statistics[39].maxPortals == 4 && statistics[39].maxVertices == 5 * 4);
    CHECK_THROWS(std::overflow_error, day12::shortestCrossing(plus, 40));

    // Distance sums: two traversals of 2^63 - 2 plus one crossing is 2^64 - 3, which fits; with
    // 2^63 - 1 the sum would reach the sentinel and must be rejected.
    const Coordinate halfSide = Coordinate{1} << 40;
    for (const Distance length : {(Distance{1} << 63) - 2, (Distance{1} << 63) - 1}) {
        const std::vector<Summary> corridor = {
            makeSummary(halfSide, {{Side::east, 0}, {Side::west, 0}}, {0, length, length, 0})};
        if (length == (Distance{1} << 63) - 2) {
            const Summary block = day12::composeBlock(std::vector<RoomId>{0, 0, 0, 0}, 2, corridor, halfSide);
            CHECK(block.portals ==
                  (std::vector<Portal>{{Side::east, 0}, {Side::east, halfSide}, {Side::west, 0}, {Side::west, halfSide}}));
            CHECK(day12::crossingDistance(block) == inf - 2);
            CHECK(block.distance(0, 1) == inf); // the rows are separate components
        } else {
            CHECK_THROWS(std::overflow_error,
                         day12::composeBlock(std::vector<RoomId>{0, 0, 0, 0}, 2, corridor, halfSide));
        }
    }
    // Block side overflow inside composition.
    const std::vector<Summary> huge = {makeSummary(Coordinate{1} << 63, {}, {})};
    CHECK_THROWS(std::overflow_error, day12::composeBlock(std::vector<RoomId>{0, 0, 0, 0}, 2, huge, Coordinate{1} << 63));

    // Allocation limits.
    day12::Limits tight;
    tight.maxPortals = 3;
    CHECK_THROWS(std::length_error, day12::shortestCrossing(workshop, 0, tight));
    day12::Limits fewVertices;
    fewVertices.maxVertices = 10;
    CHECK(day12::shortestCrossing(workshop, 0, fewVertices) == 6);
    CHECK_THROWS(std::length_error, day12::shortestCrossing(workshop, 1, fewVertices));
    day12::Limits portals36;
    portals36.maxPortals = 36;
    const Workshop open = day12::parseWorkshop("Room \"T\":\n\nTTT\nTTT\nTTT\n\n.\n");
    CHECK(day12::shortestCrossing(open, 2, portals36) == 8);
    CHECK_THROWS(std::length_error, day12::shortestCrossing(open, 3, portals36));
}

void testParsing() {
    const Workshop lf = day12::parseWorkshop(example);
    const Workshop crlf = day12::parseWorkshop(withCrlf(example));
    std::string noFinalNewline = example;
    noFinalNewline.pop_back();
    const Workshop bare = day12::parseWorkshop(noFinalNewline);
    std::string doubleBlank = example;
    for (std::size_t at = doubleBlank.find("\n\nRoom"); at != std::string::npos;
         at = doubleBlank.find("\n\nRoom", at + 3)) {
        doubleBlank.insert(at, "\n");
    }
    const Workshop spaced = day12::parseWorkshop(doubleBlank);
    for (const Workshop* other : {&crlf, &bare, &spaced}) {
        CHECK(other->names == lf.names);
        CHECK(other->templates == lf.templates);
        CHECK(other->floors == lf.floors);
        CHECK(other->root == lf.root);
    }
    std::istringstream stream(withCrlf(example));
    CHECK(day12::shortestCrossing(day12::parseWorkshop(stream), 1) == 40);

    const std::string room = "Room \"T\":\n\nT\n\n#.#\n...\n#.#\n";
    CHECK(day12::parseWorkshop(room).floorSide == 3);
    const auto rejects = [](const std::string& text) {
        try {
            (void)day12::parseWorkshop(text);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    CHECK(rejects(""));
    CHECK(rejects("\n\n"));
    CHECK(rejects("Room \"T\":\n\nT\n"));                        // no mundane layout
    CHECK(rejects("Room \"T\":\nT\n\n#.#\n...\n#.#\n"));          // no blank line after the header
    CHECK(rejects("Room \"T\"\n\nT\n\n#.#\n...\n#.#\n"));         // missing colon
    CHECK(rejects("Room \"TT\":\n\nT\n\n#.#\n...\n#.#\n"));       // two-character name
    CHECK(rejects("Room \"\"\":\n\nT\n\n#.#\n...\n#.#\n"));       // quote as a name
    CHECK(rejects("Room \" \":\n\nT\n\n#.#\n...\n#.#\n"));        // space as a name
    CHECK(rejects("room \"T\":\n\nT\n\n#.#\n...\n#.#\n"));        // case-sensitive keyword
    CHECK(rejects("Room \"t\":\n\nt\n\n#.#\n...\n#.#\n"));        // no room T (t is different)
    CHECK(rejects(room + "\nRoom \"T\":\n\nT\n\n#.#\n...\n#.#\n")); // duplicate
    CHECK(rejects("Room \"T\":\n\nX\n\n#.#\n...\n#.#\n"));        // undefined reference
    CHECK(rejects("Room \"T\":\n\nTT\nT\n\n#.#\n...\n#.#\n"));    // ragged template
    CHECK(rejects("Room \"T\":\n\nTT\n\n#.#\n...\n#.#\n"));       // non-square template
    CHECK(rejects("Room \"T\":\n\nT\n\n#.#\n...\n"));             // non-square layout
    CHECK(rejects("Room \"T\":\n\nT\n\n#.#\n..\n#.#\n"));         // ragged layout
    CHECK(rejects("Room \"T\":\n\nT\n\n#.#\n.x.\n#.#\n"));        // unknown cell
    CHECK(rejects("Room \"T\":\n\nT\n\n#.#\n. .\n#.#\n"));        // space in a layout
    CHECK(rejects("Room \"T\":\n\nT \n\n#.#\n...\n#.#\n"));       // trailing space
    CHECK(rejects("Room \"T\":\n\nT\n\n#.#\n...\r\r\n#.#\n"));    // stray carriage return
    CHECK(rejects(room + "\nRoom \"a\":\n\naa\naa\n\n#.#\n...\n#.#\n")); // template side differs
    CHECK(rejects(room + "\nRoom \"a\":\n\na\n\n#.###\n.....\n#.###\n#####\n###.#\n")); // floor side
    CHECK(rejects(room + "\nextra\n"));                            // trailing garbage

    // Doorway layouts: exactly one walkable cell per outer wall.
    CHECK(rejects("Room \"T\":\n\nT\n\n###\n...\n#.#\n"));   // no north doorway
    CHECK(rejects("Room \"T\":\n\nT\n\n#.#\n#..\n#.#\n"));   // no west doorway
    CHECK(rejects("Room \"T\":\n\nT\n\n...\n...\n#.#\n"));   // three north doorways (and corners)
    CHECK(rejects("Room \"T\":\n\nT\n\n#.##\n...#\n#..#\n#.##\n"));      // no east doorway
    CHECK(rejects("Room \"T\":\n\nT\n\n#.##\n....\n#...\n#.##\n"));      // two east doorways
    CHECK(rejects("Room \"T\":\n\nT\n\n.##\n...\n#.#\n"));   // corner on north/west plus another west
    CHECK(rejects("Room \"T\":\n\nT\n\n#\n"));               // a wall cell has no doorways
    CHECK(!rejects("Room \"T\":\n\nT\n\n.##\n#..\n#.#\n"));  // a corner doorway serves both walls
    CHECK(!rejects("Room \"T\":\n\nT\n\n.\n"));
}

// ---- Randomized comparison against the explicit grid ----

struct Random {
    std::uint64_t state;

    std::uint64_t next() {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15u);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
        return z ^ (z >> 31);
    }

    std::size_t below(std::size_t n) { return static_cast<std::size_t>(next() % n); }
};

std::vector<std::string> randomFloor(Random& random, std::size_t m, const std::size_t (&preferred)[4]) {
    for (;;) {
        std::vector<std::string> rows(m, std::string(m, '#'));
        const std::size_t density = 3 + random.below(6); // walkable interior per 10 cells
        for (std::size_t r = 1; r + 1 < m; ++r) {
            for (std::size_t c = 1; c + 1 < m; ++c) {
                rows[r][c] = random.below(10) < density ? '.' : '#';
            }
        }
        std::size_t offset[4];
        for (std::size_t s = 0; s < 4; ++s) {
            offset[s] = random.below(4) != 0 ? preferred[s] : random.below(m);
        }
        rows[0][offset[0]] = '.';
        rows[offset[1]][m - 1] = '.';
        rows[m - 1][offset[2]] = '.';
        rows[offset[3]][0] = '.';
        std::size_t counts[4] = {};
        for (std::size_t k = 0; k < m; ++k) {
            counts[0] += rows[0][k] == '.';
            counts[1] += rows[k][m - 1] == '.';
            counts[2] += rows[m - 1][k] == '.';
            counts[3] += rows[k][0] == '.';
        }
        if (counts[0] == 1 && counts[1] == 1 && counts[2] == 1 && counts[3] == 1) {
            return rows;
        }
    }
}

void testGenerated() {
    Random random{2026};
    const std::string pool = "T9tA2a0Zz";
    std::size_t systems = 0;
    std::size_t comparisons = 0;
    std::size_t reachable = 0;
    std::size_t deepest = 0;
    std::size_t maxPortals = 0;
    for (int round = 0; round < 400; ++round) {
        const std::size_t roomCount = 1 + random.below(4);
        const std::size_t m = 1 + random.below(7);
        const std::size_t b = 1 + random.below(3);
        std::size_t preferred[4];
        for (std::size_t& offset : preferred) {
            offset = random.below(2) == 0 ? (m - 1) / 2 : random.below(m);
        }
        const std::string names = pool.substr(0, roomCount);
        std::string text;
        for (const char name : names) {
            text += std::string("Room \"") + name + "\":\n\n";
            for (std::size_t r = 0; r < b; ++r) {
                for (std::size_t c = 0; c < b; ++c) {
                    text += names[random.below(names.size())];
                }
                text += '\n';
            }
            text += '\n';
            for (const std::string& row : randomFloor(random, m, preferred)) {
                text += row + '\n';
            }
            text += '\n';
        }
        const Workshop workshop = day12::parseWorkshop(random.below(2) == 0 ? text : withCrlf(text));
        ++systems;
        std::size_t side = m;
        for (unsigned depth = 0; depth <= 5 && side <= 60; ++depth, side *= b) {
            const std::vector<Summary> summaries = day12::summarize(workshop, depth);
            for (RoomId room = 0; room < workshop.roomCount(); ++room) {
                const Grid grid = expandRoom(workshop, room, depth);
                CHECK(summaries[room] == referenceSummary(grid));
                maxPortals = std::max(maxPortals, summaries[room].size());
                ++comparisons;
            }
            const std::optional<Distance> expected = referenceCrossing(expandRoom(workshop, workshop.root, depth));
            CHECK(day12::crossingDistance(summaries[workshop.root]) == expected);
            reachable += expected.has_value();
            deepest = std::max<std::size_t>(deepest, depth);
            if (b == 1) break;
        }
    }
    std::cout << "generated: " << systems << " room systems, " << comparisons << " summaries equal to the explicit grid, "
              << reachable << " reachable crossings, depth up to " << deepest << ", up to " << maxPortals
              << " portals\n";
    CHECK(reachable >= 100);
    CHECK(deepest >= 4);
}

// An unexpected exception counts as a failure instead of ending the run.
void runTest(const char* name, void (*test)()) {
    try {
        test();
    } catch (const std::exception& error) {
        ++failures;
        std::cerr << "FAILED: " << name << " threw: " << error.what() << '\n';
    }
}

} // namespace

int main() {
    runTest("testExample", testExample);
    runTest("testSingleRoom", testSingleRoom);
    runTest("testConnectivity", testConnectivity);
    runTest("testComposition", testComposition);
    runTest("testRoomSystems", testRoomSystems);
    runTest("testNumericBoundaries", testNumericBoundaries);
    runTest("testParsing", testParsing);
    runTest("testGenerated", testGenerated);
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day12 tests passed\n";
    return EXIT_SUCCESS;
}
