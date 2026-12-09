#include "day09.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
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

using day09::Board;
using day09::Contradiction;
using day09::EdgeState;
using day09::east;
using day09::north;
using day09::parseBoard;
using day09::positionFactor;
using day09::render;
using day09::repair;
using day09::south;
using day09::Tile;
using day09::TraceNetwork;
using day09::west;

constexpr std::uint64_t uint64Max = std::numeric_limits<std::uint64_t>::max();

constexpr std::string_view example1 = "...#..\n......\nF...F.\nL..7..\n......\n...#..\n";
constexpr std::string_view repaired1 = "F-7#F7\nL.....\nF..JF.\nL..7..\nF.....\nL-J#LJ\n";
constexpr std::string_view example2 = "F-7\n|#|\nL-J\n";
constexpr std::string_view example3 = "..........\n.|.F..|...\n..|....-..\n...L.F-..J\nL...#...-.\n"
                                      ".....-...|\n..7#L..|..\n|.........\n..||..-.-.\n..........\n";
constexpr std::string_view repaired3 = "F7F-.....7\n|||F..|L..\n..||FJL-..\n...LJF-..J\nL..7#L..-7\n"
                                       "F..JF-.F7|\n|F7#L..|||\n|||F...JLJ\n||||..---7\nLJLJL----J\n";

// ---- Compile-time checks ----

static_assert(day09::opposite(north) == south && day09::opposite(east) == west);
static_assert(day09::opposite(south) == north && day09::opposite(west) == east);
static_assert(day09::opposite(north | east) == (south | west));
static_assert(positionFactor(0, 0) == 1 && positionFactor(2, 3) == 3003);
static_assert(day09::part1(parseBoard(example2)) == 50104);
static_assert(day09::part1(parseBoard(example1)) == 290521);
static_assert(render(repair(parseBoard(example1))) == repaired1);

Board parseText(std::string_view text) { return parseBoard(text); }

std::vector<std::string> rowsOf(const Board& board) {
    std::vector<std::string> rows;
    std::istringstream lines(render(board));
    for (std::string line; std::getline(lines, line);) {
        rows.push_back(line);
    }
    return rows;
}

std::string joinRows(const std::vector<std::string>& rows) {
    std::string text;
    for (const std::string& row : rows) {
        text += row + '\n';
    }
    return text;
}

// ---- Independent reference: per-tile sets of possible shapes, repeated full-grid passes ----

constexpr std::array<int, 4> rowStep{-1, 0, 1, 0}; // N, E, S, W
constexpr std::array<int, 4> columnStep{0, 1, 0, -1};
constexpr std::string_view directionLetters = "NESW";

struct ReferenceShape {
    char symbol;
    std::string_view letters; // connected directions
    std::uint64_t cost;
};
constexpr std::array<ReferenceShape, 6> referenceShapes{{
    {'|', "NS", 2}, {'-', "EW", 3}, {'F', "SE", 5}, {'7', "SW", 7}, {'L', "NE", 11}, {'J', "NW", 13},
}};

bool shapeConnects(int shape, int direction) {
    return referenceShapes[static_cast<std::size_t>(shape)].letters.find(
               directionLetters[static_cast<std::size_t>(direction)]) != std::string_view::npos;
}

// domains[r][c]: bit s set while shape s is still possible (unused for obstructions).
using Domains = std::vector<std::vector<unsigned>>;

bool isOpen(const std::vector<std::string>& rows, int r, int c) {
    return r >= 0 && c >= 0 && r < static_cast<int>(rows.size()) && c < static_cast<int>(rows[0].size()) &&
           rows[r][c] != '#';
}

Domains initialDomains(const std::vector<std::string>& rows) {
    Domains domains(rows.size(), std::vector<unsigned>(rows[0].size(), 0));
    for (std::size_t r = 0; r < rows.size(); ++r) {
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            if (rows[r][c] == '.') {
                domains[r][c] = 0x3F;
            }
            for (int s = 0; s < 6; ++s) {
                if (referenceShapes[static_cast<std::size_t>(s)].symbol == rows[r][c]) {
                    domains[r][c] = 1u << s;
                }
            }
        }
    }
    return domains;
}

// Repeated full-grid passes removing every shape that lacks support from a neighbor (or that
// leads off the board or into an obstruction); returns the number of passes.
int localPasses(const std::vector<std::string>& rows, Domains& domains) {
    const int height = static_cast<int>(rows.size());
    const int width = static_cast<int>(rows[0].size());
    int passes = 0;
    for (bool changed = true; changed;) {
        changed = false;
        ++passes;
        for (int r = 0; r < height; ++r) {
            for (int c = 0; c < width; ++c) {
                if (!isOpen(rows, r, c)) {
                    continue;
                }
                for (int s = 0; s < 6; ++s) {
                    if ((domains[r][c] & (1u << s)) == 0) {
                        continue;
                    }
                    bool supported = true;
                    for (int d = 0; d < 4 && supported; ++d) {
                        const bool wanted = shapeConnects(s, d);
                        const int nr = r + rowStep[static_cast<std::size_t>(d)];
                        const int nc = c + columnStep[static_cast<std::size_t>(d)];
                        if (!isOpen(rows, nr, nc)) {
                            supported = !wanted;
                            continue;
                        }
                        bool found = false;
                        for (int t = 0; t < 6 && !found; ++t) {
                            found = (domains[nr][nc] & (1u << t)) != 0 && shapeConnects(t, (d + 2) % 4) == wanted;
                        }
                        supported = found;
                    }
                    if (!supported) {
                        domains[r][c] &= ~(1u << s);
                        changed = true;
                    }
                }
            }
        }
    }
    return passes;
}

bool anyEmpty(const std::vector<std::string>& rows, const Domains& domains) {
    for (std::size_t r = 0; r < rows.size(); ++r) {
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            if (rows[r][c] != '#' && domains[r][c] == 0) {
                return true;
            }
        }
    }
    return false;
}

// The board with every single-shape tile filled in.
std::vector<std::string> knownRows(const std::vector<std::string>& rows, const Domains& domains) {
    std::vector<std::string> known = rows;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            for (int s = 0; s < 6; ++s) {
                if (rows[r][c] != '#' && domains[r][c] == 1u << s) {
                    known[r][c] = referenceShapes[static_cast<std::size_t>(s)].symbol;
                }
            }
        }
    }
    return known;
}

struct ReferenceResult {
    bool contradiction = false;
    std::vector<std::string> rows;
    int passes = 0;
};

ReferenceResult referenceSolve(const std::vector<std::string>& rows) {
    Domains domains = initialDomains(rows);
    ReferenceResult result;
    result.passes = localPasses(rows, domains);
    result.contradiction = anyEmpty(rows, domains);
    result.rows = knownRows(rows, domains);
    return result;
}

std::uint64_t referencePrintTime(const std::vector<std::string>& rows) {
    std::uint64_t total = 0;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            for (const ReferenceShape& shape : referenceShapes) {
                if (shape.symbol == rows[r][c]) {
                    total += shape.cost * (1 + r + 1000 * c);
                }
            }
        }
    }
    return total;
}

// Every edge agrees with both endpoints' masks, boundary and obstruction edges are disconnected,
// and no rule applies any more (the fixed point is closed).
bool consistentFixedPoint(const TraceNetwork& network, const Board& board) {
    for (std::size_t r = 0; r < network.height(); ++r) {
        for (std::size_t c = 0; c < network.width(); ++c) {
            if (board.at(r, c).isObstruction()) {
                continue;
            }
            for (int d = 0; d < 4; ++d) {
                const auto direction = static_cast<day09::DirectionMask>(1u << d);
                const EdgeState state = network.edge(r, c, direction);
                const long long nr = static_cast<long long>(r) + rowStep[static_cast<std::size_t>(d)];
                const long long nc = static_cast<long long>(c) + columnStep[static_cast<std::size_t>(d)];
                const bool outside = nr < 0 || nc < 0 || nr >= static_cast<long long>(board.height) ||
                                     nc >= static_cast<long long>(board.width);
                if (outside || board.at(static_cast<std::size_t>(nr), static_cast<std::size_t>(nc)).isObstruction()) {
                    if (state != EdgeState::disconnected) {
                        return false;
                    }
                } else if (network.edge(static_cast<std::size_t>(nr), static_cast<std::size_t>(nc),
                                        day09::opposite(direction)) != state) {
                    return false;
                }
                if (((network.connectedDirections(r, c) & direction) != 0) != (state == EdgeState::connected) ||
                    ((network.unknownDirections(r, c) & direction) != 0) != (state == EdgeState::unknown)) {
                    return false;
                }
            }
            const int connected = std::popcount(network.connectedDirections(r, c));
            const int unknown = std::popcount(network.unknownDirections(r, c));
            if (connected > 2 || connected + unknown < 2 || (unknown > 0 && (connected == 2 || connected + unknown == 2))) {
                return false;
            }
        }
    }
    return true;
}

// ---- Tests ----

void testShapes() {
    const std::string_view symbols = "|-F7LJ";
    const std::array<day09::DirectionMask, 6> masks{north | south, east | west, south | east,
                                                    south | west,  north | east, north | west};
    const std::array<std::uint64_t, 6> costs{2, 3, 5, 7, 11, 13};
    for (std::size_t i = 0; i < 6; ++i) {
        const auto tile = day09::tileFromSymbol(symbols[i]);
        CHECK(tile && tile->isTrace() && tile->directions() == masks[i] && tile->symbol() == symbols[i]);
        CHECK(tile && tile->shape()->cost == costs[i]);
        CHECK(Tile::trace(masks[i]) == *tile);
        CHECK(day09::tileFromSymbol(symbols[i]) == Tile::trace(masks[i]));
    }
    CHECK(day09::tileFromSymbol('#') == Tile::obstruction() && Tile::obstruction().symbol() == '#');
    CHECK(day09::tileFromSymbol('.') == Tile::unknown() && Tile::unknown().symbol() == '.');
    CHECK(Tile::obstruction().directions() == 0 && Tile::obstruction().shape() == nullptr);
    CHECK(!Tile::unknown().isTrace() && !Tile::obstruction().isTrace() && !Tile::obstruction().isUnknown());
    for (const char symbol : std::string_view("S0 *|x7f")) {
        CHECK(day09::tileFromSymbol(symbol).has_value() == (symbol == '|' || symbol == '7'));
    }
    for (unsigned mask = 0; mask < 16; ++mask) {
        if (std::popcount(mask) != 2) {
            CHECK_THROWS(std::invalid_argument, Tile::trace(static_cast<day09::DirectionMask>(mask)));
        }
    }
}

void testExamples() {
    const Board board1 = parseText(example1);
    CHECK(board1.height == 6 && board1.width == 6);
    CHECK(render(repair(board1)) == repaired1);
    CHECK(day09::part1(board1) == 290521);

    const Board board2 = parseText(example2);
    CHECK(repair(board2) == board2); // already complete
    CHECK(day09::part1(board2) == 50104);

    const Board board3 = parseText(example3);
    CHECK(render(repair(board3)) == repaired3);
    CHECK(day09::part1(board3) == 1853455);

    // Example 1 in detail: (0, 1) has two connections, so its south edge is a forced disconnection
    // and (1, 1) stays unknown with only its east-west options left.
    TraceNetwork network(board1);
    network.propagate();
    CHECK(network.edge(0, 1, south) == EdgeState::disconnected);
    CHECK(network.edge(1, 1, north) == EdgeState::disconnected);
    CHECK(network.connectedDirections(0, 1) == (east | west));
    CHECK(network.edge(1, 0, east) == EdgeState::connected && network.edge(1, 1, west) == EdgeState::connected);
    CHECK(network.connectedDirections(1, 1) == west && network.unknownDirections(1, 1) == (east | south));
    CHECK(consistentFixedPoint(network, board1));
    CHECK(network.edge(0, 3, east) == EdgeState::disconnected); // obstruction
    CHECK(network.edge(0, 0, north) == EdgeState::disconnected && network.edge(5, 5, east) == EdgeState::disconnected);
    CHECK_THROWS(std::out_of_range, network.edge(6, 0, north));
    CHECK_THROWS(std::invalid_argument, network.edge(0, 0, north | east));

    const day09::PropagationStats& stats = network.stats();
    CHECK(stats.originalConnected == 7 && stats.originalDisconnected == 6); // the four given traces
    CHECK(stats.deducedConnected > 0 && stats.deducedDisconnected > 0 && stats.unknownEdges() > 0);
    CHECK(stats.queuePops == stats.queuePushes);

    // Every example agrees with the reference.
    for (const std::string_view text : {example1, example2, example3}) {
        const ReferenceResult reference = referenceSolve(rowsOf(parseText(text)));
        CHECK(!reference.contradiction && joinRows(reference.rows) == render(repair(parseText(text))));
        CHECK(referencePrintTime(reference.rows) == day09::part1(parseText(text)));
    }
}

void testSmallBoards() {
    auto repaired = [](std::string_view text) { return render(repair(parseText(text))); };
    CHECK(repaired("#\n") == "#\n"); // minimum size, nothing to print
    CHECK(day09::part1(parseText("#")) == 0);
    CHECK(repaired("##\n##\n") == "##\n##\n");
    CHECK(repaired("..\n..\n") == "F7\nLJ\n");         // forced connections at every corner
    CHECK(repaired("...\n...\n") == "F-7\nL-J\n");     // cascade: corners first, then the middle
    CHECK(repaired("..\n..\n..\n") == "F7\n||\nLJ\n"); // the transposed rectangle
    CHECK(repaired("....\n....\n") == "F..7\nL..J\n"); // one ring or two squares: ambiguous
    CHECK(repaired("F7..\n....\n") == "F7F7\nLJLJ\n"); // the given 7 decides it
    CHECK(repaired("...\n.#.\n...\n") == "F-7\n|#|\nL-J\n");
    CHECK(day09::part1(parseText("..\n..\n")) == 5 * 1 + 7 * 1001 + 11 * 2 + 13 * 1002);

    // Already complete boards stay unchanged and need no deduction.
    for (const std::string_view text : {example2, std::string_view("F7\nLJ\n"), std::string_view("F7F7\nLJLJ\n#F7#\n#LJ#\n")}) {
        TraceNetwork network(parseText(text));
        network.propagate();
        CHECK(render(network.reconstruct()) == text);
        CHECK(network.stats().deducedConnected == 0 && network.stats().deducedDisconnected == 0);
        CHECK(network.stats().unknownEdges() == 0);
    }

    // Each of these agrees with the reference too, including the partially resolved ones.
    for (const std::string_view text : {"..\n..\n", "...\n...\n", "....\n....\n", "#..#\n....\n....\n#..#\n",
                                        ".....\n.....\n.....\n.....\n", "F7...\n...#.\n...#.\n.....\n"}) {
        const ReferenceResult reference = referenceSolve(rowsOf(parseText(text)));
        CHECK(!reference.contradiction && joinRows(reference.rows) == repaired(text));
    }
}

void testContradictions() {
    auto contradicts = [](std::string_view text) {
        try {
            (void)repair(parseText(text));
        } catch (const Contradiction&) {
            return true;
        }
        return false;
    };
    auto message = [](std::string_view text) -> std::string {
        try {
            (void)repair(parseText(text));
        } catch (const Contradiction& error) {
            return error.what();
        }
        return "";
    };
    auto contains = [](const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; };

    CHECK(contains(message("."), "row 0, column 0: fewer than two possible connections"));
    CHECK(contains(message("F"), "leads off the board"));
    CHECK(contains(message("..|\n..|\n"), "leads off the board"));
    CHECK(contains(message("F#\n..\n"), "leads into an obstruction"));
    CHECK(contains(message("F--7\n|L7|\n|LJ|\nL--J\n"), "original traces disagree")); // (1, 1) should be F
    CHECK(contains(message("...\n"), "fewer than two possible connections"));       // ends of a corridor
    CHECK(contains(message(".#\n##\n"), "fewer than two possible connections"));
    CHECK(contains(message("F7.\nLJ.\n...\n"), "fewer than two possible connections"));
    CHECK(contains(message("F-7.\n|.|.\nL-J.\n....\n"), "fewer than two possible connections"));
    CHECK(contradicts(".....\n.-.-.\n.....\n")); // the middle tile is forced into a dead end
    CHECK(contradicts("-"));
    CHECK(contradicts("|#|\n"));

    // Consistent traces around (1, 1) all lead into it.
    CHECK(contains(message("F7###\nL.--7\n#L--J\n"), "row 1, column 1: more than two connections"));
    // 19 open tiles: every grid cycle has even length, so no complete board exists; local
    // propagation finds this too, as does the reference.
    CHECK(contradicts("F....\n.....\n...#.\n.....\n"));
    CHECK(referenceSolve({"F....", ".....", "...#.", "....."}).contradiction);
}

void testParsing() {
    const Board lf = parseText("F7\nLJ\n");
    CHECK(lf.height == 2 && lf.width == 2 && lf.tiles.size() == 4);
    CHECK(parseText("F7\r\nLJ\r\n") == lf);
    CHECK(parseText("F7\nLJ") == lf);       // no final newline
    CHECK(parseText("F7\r\nLJ") == lf);
    CHECK(parseText("F7\nLJ\n\n\r\n") == lf); // trailing blank lines
    std::istringstream stream("F7\r\nLJ");
    CHECK(parseBoard(stream) == lf);
    CHECK(lf.at(0, 1) == Tile::trace(south | west) && lf.at(1, 0) == Tile::trace(north | east));

    const Board wide = parseText("#.|-F7LJ\n");
    CHECK(wide.height == 1 && wide.width == 8 && render(wide) == "#.|-F7LJ\n");

    CHECK_THROWS(std::invalid_argument, parseText(""));
    CHECK_THROWS(std::invalid_argument, parseText("\n\r\n"));
    CHECK_THROWS(std::invalid_argument, parseText("F7\nL\n"));   // ragged
    CHECK_THROWS(std::invalid_argument, parseText("F7\nLJJ\n")); // ragged
    CHECK_THROWS(std::invalid_argument, parseText("F7\n\nLJ\n")); // blank line inside
    CHECK_THROWS(std::invalid_argument, parseText("\nF7\nLJ\n"));
    CHECK_THROWS(std::invalid_argument, parseText("F7\nLS\n"));   // unknown symbol
    CHECK_THROWS(std::invalid_argument, parseText("F 7\n"));
    CHECK_THROWS(std::invalid_argument, parseText("F\r7\n"));
    CHECK_THROWS(std::invalid_argument, parseText("F7\tLJ\n"));
    CHECK_THROWS(std::invalid_argument, parseText(std::string_view("F\0", 2)));
    try {
        (void)parseText("F7\nL?\n");
    } catch (const std::invalid_argument& error) {
        CHECK(std::string(error.what()) == "line 2: column 2: unexpected character (code 63)");
    }

    // Hand-built boards are checked before use.
    CHECK_THROWS(std::invalid_argument, TraceNetwork(Board{}));
    CHECK_THROWS(std::invalid_argument, TraceNetwork(Board{2, 2, std::vector<Tile>(3)}));
    CHECK_THROWS(std::invalid_argument, day09::printTime(Board{1, 0, {}}));
    CHECK_THROWS(std::invalid_argument, day09::printTime(Board{std::size_t{1} << 40, std::size_t{1} << 40, {}}));
    CHECK_THROWS(std::invalid_argument,
                 day09::printTime(Board{std::numeric_limits<std::size_t>::max(), 2, std::vector<Tile>(2)}));
}

void testScoring() {
    CHECK(positionFactor(0, 0) == 1);
    CHECK(positionFactor(5, 0) == 6);
    CHECK(positionFactor(0, 5) == 5001);
    CHECK(positionFactor(9, 9) == 9010);
    // The largest representable factors, and one past them.
    CHECK(positionFactor(uint64Max - 1, 0) == uint64Max);
    CHECK_THROWS(std::overflow_error, positionFactor(uint64Max, 0));
    CHECK(positionFactor(614, 18'446'744'073'709'551) == uint64Max);
    CHECK_THROWS(std::overflow_error, positionFactor(615, 18'446'744'073'709'551));
    CHECK_THROWS(std::overflow_error, positionFactor(0, 18'446'744'073'709'552));
    CHECK_THROWS(std::overflow_error, positionFactor(0, uint64Max));

    const Tile vertical = Tile::trace(north | south);
    const Tile corner = Tile::trace(north | west);
    CHECK(day09::tileTime(corner, 2, 3) == 13 * 3003);
    CHECK(day09::tileTime(Tile::unknown(), 2, 3) == 0 && day09::tileTime(Tile::obstruction(), 2, 3) == 0);
    CHECK(day09::tileTime(Tile::unknown(), uint64Max, uint64Max) == 0); // no factor needed
    CHECK(day09::tileTime(vertical, uint64Max / 2 - 1, 0) == uint64Max - 1);
    CHECK_THROWS(std::overflow_error, day09::tileTime(vertical, uint64Max / 2, 0));
    CHECK_THROWS(std::overflow_error, day09::tileTime(corner, 614, 18'446'744'073'709'551));
    CHECK(day09::detail::checkedAdd(uint64Max - 5, 5) == uint64Max);
    CHECK_THROWS(std::overflow_error, day09::detail::checkedAdd(uint64Max - 5, 6));
    CHECK(day09::detail::checkedMultiply(0, uint64Max) == 0);
    CHECK_THROWS(std::overflow_error, day09::detail::checkedMultiply(2, uint64Max / 2 + 1));

    // Unknown traces and obstructions contribute nothing; each trace its cost times its factor.
    CHECK(day09::printTime(parseText("....\n#..#\n")) == 0);
    CHECK(day09::printTime(parseText(".|\n..\n")) == 2 * 1001);
    CHECK(day09::printTime(parseText("..\n.J\n")) == 13 * 1002);
    CHECK(day09::printTime(parseText("|-F7LJ")) == 2 * 1 + 3 * 1001 + 5 * 2001 + 7 * 3001 + 11 * 4001 + 13 * 5001);
}

// A random complete board: 2 x 2 rings, then random flips of 2 x 2 squares with exactly two
// parallel edges (which keep every degree at 2 and merge or split rings), then some rings and
// leftover tiles become obstructions.
std::vector<std::string> randomCompleteBoard(std::mt19937_64& generator, int height, int width) {
    std::vector<std::vector<bool>> horizontal(static_cast<std::size_t>(height), std::vector<bool>(static_cast<std::size_t>(width)));
    std::vector<std::vector<bool>> vertical = horizontal; // (r, c)-(r + 1, c)
    std::vector<std::string> rows(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '#'));
    for (int r = 0; r + 1 < height; r += 2) {
        for (int c = 0; c + 1 < width; c += 2) {
            if (generator() % 8 == 0) {
                continue;
            }
            horizontal[r][c] = horizontal[r + 1][c] = vertical[r][c] = vertical[r][c + 1] = true;
            rows[r][c] = rows[r][c + 1] = rows[r + 1][c] = rows[r + 1][c + 1] = '.';
        }
    }
    const int flips = height * width * static_cast<int>(generator() % 6);
    for (int i = 0; i < flips && height > 1 && width > 1; ++i) {
        const int r = static_cast<int>(generator() % static_cast<unsigned>(height - 1));
        const int c = static_cast<int>(generator() % static_cast<unsigned>(width - 1));
        if (rows[r][c] == '#' || rows[r][c + 1] == '#' || rows[r + 1][c] == '#' || rows[r + 1][c + 1] == '#') {
            continue;
        }
        const bool across = horizontal[r][c] && horizontal[r + 1][c];
        const bool down = vertical[r][c] && vertical[r][c + 1];
        const bool anyAcross = horizontal[r][c] || horizontal[r + 1][c];
        const bool anyDown = vertical[r][c] || vertical[r][c + 1];
        if ((across && !anyDown) || (down && !anyAcross)) {
            horizontal[r][c] = horizontal[r + 1][c] = !across;
            vertical[r][c] = vertical[r][c + 1] = across;
        }
    }

    // Shapes from the edges.
    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            if (rows[r][c] == '#') {
                continue;
            }
            std::string letters;
            if (r > 0 && vertical[r - 1][c]) letters += 'N';
            if (horizontal[r][c]) letters += 'E';
            if (vertical[r][c]) letters += 'S';
            if (c > 0 && horizontal[r][c - 1]) letters += 'W';
            for (const ReferenceShape& shape : referenceShapes) {
                bool same = letters.size() == 2;
                for (const char letter : letters) {
                    same = same && shape.letters.find(letter) != std::string_view::npos;
                }
                if (same) {
                    rows[r][c] = shape.symbol;
                }
            }
        }
    }

    // Some whole rings become obstructions.
    std::vector<std::vector<bool>> seen(static_cast<std::size_t>(height), std::vector<bool>(static_cast<std::size_t>(width)));
    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            if (rows[r][c] == '#' || seen[r][c]) {
                continue;
            }
            std::vector<std::pair<int, int>> ring;
            std::vector<std::pair<int, int>> stack{{r, c}};
            seen[r][c] = true;
            while (!stack.empty()) {
                const auto [tr, tc] = stack.back();
                stack.pop_back();
                ring.push_back({tr, tc});
                for (int d = 0; d < 4; ++d) {
                    for (const ReferenceShape& shape : referenceShapes) {
                        if (shape.symbol == rows[tr][tc] && shape.letters.find(directionLetters[static_cast<std::size_t>(d)]) != std::string_view::npos) {
                            const int nr = tr + rowStep[static_cast<std::size_t>(d)];
                            const int nc = tc + columnStep[static_cast<std::size_t>(d)];
                            if (!seen[nr][nc]) {
                                seen[nr][nc] = true;
                                stack.push_back({nr, nc});
                            }
                        }
                    }
                }
            }
            if (generator() % 6 == 0) {
                for (const auto& [tr, tc] : ring) {
                    rows[tr][tc] = '#';
                }
            }
        }
    }
    return rows;
}

void testGenerated() {
    std::mt19937_64 generator(909);
    std::size_t deduced = 0;
    std::size_t unresolved = 0;
    int maximumPasses = 0;
    for (int sample = 0; sample < 3000; ++sample) {
        const int height = 1 + static_cast<int>(generator() % 14);
        const int width = 1 + static_cast<int>(generator() % 14);
        const std::vector<std::string> complete = randomCompleteBoard(generator, height, width);
        const Board completeBoard = parseText(joinRows(complete));
        CHECK(repair(completeBoard) == completeBoard);

        const std::array<unsigned, 5> hidePercent{0, 30, 60, 85, 100};
        std::vector<std::string> puzzle = complete;
        const unsigned hide = hidePercent[generator() % hidePercent.size()];
        for (std::string& row : puzzle) {
            for (char& symbol : row) {
                if (symbol != '#' && generator() % 100 < hide) {
                    symbol = '.';
                }
            }
        }

        const Board board = parseText(joinRows(puzzle));
        TraceNetwork network(board);
        network.propagate();
        const Board result = network.reconstruct();
        CHECK(consistentFixedPoint(network, board));

        const std::vector<std::string> rows = rowsOf(result);
        for (std::size_t r = 0; r < rows.size(); ++r) {
            for (std::size_t c = 0; c < rows[r].size(); ++c) {
                CHECK(puzzle[r][c] == '.' || rows[r][c] == puzzle[r][c]); // originals preserved
                CHECK(rows[r][c] == '.' || rows[r][c] == complete[r][c]); // deductions are correct
                deduced += puzzle[r][c] == '.' && rows[r][c] != '.';
                unresolved += rows[r][c] == '.';
            }
        }

        const ReferenceResult reference = referenceSolve(puzzle);
        CHECK(!reference.contradiction && reference.rows == rows);
        CHECK(referencePrintTime(rows) == day09::printTime(result));
        maximumPasses = std::max(maximumPasses, reference.passes);
    }
    CHECK(deduced > 20'000 && unresolved > 20'000);
    CHECK(maximumPasses >= 6); // some deductions depend on chains of earlier ones
}

// Arbitrary boards, most of them contradictory: production and reference must agree on whether a
// contradiction exists and otherwise on the fixed point.
void testRandomBoards() {
    std::mt19937_64 generator(4242);
    const std::string_view symbols = "....#|-F7LJ";
    int contradictions = 0;
    int consistent = 0;
    for (int sample = 0; sample < 20000; ++sample) {
        const std::size_t height = 1 + generator() % 6;
        const std::size_t width = 1 + generator() % 6;
        std::vector<std::string> rows(height, std::string(width, '.'));
        for (std::string& row : rows) {
            for (char& symbol : row) {
                symbol = symbols[generator() % symbols.size()];
            }
        }
        // Half of the boards start from a valid one with a few changed tiles.
        if (sample % 2 == 0) {
            rows = randomCompleteBoard(generator, static_cast<int>(height), static_cast<int>(width));
            for (std::size_t change = generator() % 3; change > 0; --change) {
                rows[generator() % height][generator() % width] = symbols[generator() % symbols.size()];
            }
            for (std::string& row : rows) {
                for (char& symbol : row) {
                    if (generator() % 2 == 0 && symbol != '#') {
                        symbol = '.';
                    }
                }
            }
        }

        const ReferenceResult reference = referenceSolve(rows);
        bool contradiction = false;
        std::vector<std::string> result;
        try {
            TraceNetwork network(parseText(joinRows(rows)));
            network.propagate();
            CHECK(consistentFixedPoint(network, parseText(joinRows(rows))));
            result = rowsOf(network.reconstruct());
        } catch (const Contradiction&) {
            contradiction = true;
        }
        CHECK(contradiction == reference.contradiction);
        if (!contradiction && !reference.contradiction) {
            CHECK(result == reference.rows);
        }
        ++(contradiction ? contradictions : consistent);
    }
    CHECK(contradictions > 2000 && consistent > 2000);
}

// ==== Part 2 ====

constexpr std::string_view full1 = "F-7#F7\nL7|FJ|\nFJLJFJ\nL7F7L7\nFJ|L7|\nL-J#LJ\n";
constexpr std::string_view full3 = "F7F-7F7F-7\n|||FJ||L7|\n||||FJL-J|\n|LJLJF---J\nL--7#L---7\n"
                                   "F--JF-7F7|\n|F7#L7||||\n|||F7|LJLJ\n|||||L---7\nLJLJL----J\n";

static_assert(day09::part2(parseBoard(example2)) == 50104);
static_assert(day09::part2(parseBoard(example1)) == 662985);
static_assert(render(day09::solveCircuit(parseBoard(example1)).board) == full1);

using day09::CircuitStatus;
using day09::CycleRule;
using day09::solveCircuit;

// ---- Independent Part 2 reference: shape domains, repeated passes, BFS components ----

// Whether the open tiles of a fully known board form one closed circuit, by following the symbols.
bool referenceIsCircuit(const std::vector<std::string>& rows) {
    auto connects = [&](int r, int c, int d) {
        for (const ReferenceShape& shape : referenceShapes) {
            if (shape.symbol == rows[r][c]) {
                return shape.letters.find(directionLetters[static_cast<std::size_t>(d)]) != std::string_view::npos;
            }
        }
        return false;
    };
    int open = 0;
    int startRow = -1;
    int startColumn = -1;
    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        for (int c = 0; c < static_cast<int>(rows[0].size()); ++c) {
            if (rows[r][c] == '#') {
                continue;
            }
            if (rows[r][c] == '.') {
                return false;
            }
            ++open;
            if (startRow < 0) {
                startRow = r;
                startColumn = c;
            }
            for (int d = 0; d < 4; ++d) {
                const int nr = r + rowStep[static_cast<std::size_t>(d)];
                const int nc = c + columnStep[static_cast<std::size_t>(d)];
                if (connects(r, c, d) && (!isOpen(rows, nr, nc) || !connects(nr, nc, (d + 2) % 4))) {
                    return false;
                }
            }
        }
    }
    if (open == 0) {
        return false;
    }
    int length = 0;
    int r = startRow;
    int c = startColumn;
    int from = -1;
    do {
        int d = 0;
        while (!connects(r, c, d) || d == from) {
            ++d;
        }
        r += rowStep[static_cast<std::size_t>(d)];
        c += columnStep[static_cast<std::size_t>(d)];
        from = (d + 2) % 4;
        ++length;
    } while ((r != startRow || c != startColumn) && length <= open);
    return length == open;
}

enum class Outcome { complete, unresolved, contradiction };

struct ReferenceCircuit {
    Outcome outcome = Outcome::unresolved;
    std::vector<std::string> rows;
    int rounds = 0;
};

ReferenceCircuit referenceCircuit(const std::vector<std::string>& rows) {
    const int height = static_cast<int>(rows.size());
    const int width = static_cast<int>(rows[0].size());
    Domains domains = initialDomains(rows);
    ReferenceCircuit result;
    int total = 0;
    for (const std::string& row : rows) {
        total += static_cast<int>(std::count_if(row.begin(), row.end(), [](char symbol) { return symbol != '#'; }));
    }
    auto all = [&](int r, int c, int d) { // every remaining shape connects d
        for (int s = 0; s < 6; ++s) {
            if ((domains[r][c] & (1u << s)) != 0 && !shapeConnects(s, d)) {
                return false;
            }
        }
        return true;
    };
    auto some = [&](int r, int c, int d) {
        for (int s = 0; s < 6; ++s) {
            if ((domains[r][c] & (1u << s)) != 0 && shapeConnects(s, d)) {
                return true;
            }
        }
        return false;
    };
    auto possible = [&](int r, int c, int d) {
        const int nr = r + rowStep[static_cast<std::size_t>(d)];
        const int nc = c + columnStep[static_cast<std::size_t>(d)];
        return isOpen(rows, nr, nc) && some(r, c, d) && some(nr, nc, (d + 2) % 4);
    };
    // Component labels over the edges accepted by `use`, by breadth-first search.
    auto label = [&](auto use, std::vector<std::vector<int>>& component, std::vector<int>& sizes) {
        component.assign(rows.size(), std::vector<int>(rows[0].size(), -1));
        sizes.clear();
        for (int r = 0; r < height; ++r) {
            for (int c = 0; c < width; ++c) {
                if (!isOpen(rows, r, c) || component[r][c] >= 0) {
                    continue;
                }
                const int id = static_cast<int>(sizes.size());
                sizes.push_back(0);
                std::vector<std::pair<int, int>> queue{{r, c}};
                component[r][c] = id;
                for (std::size_t head = 0; head < queue.size(); ++head) {
                    const auto [qr, qc] = queue[head];
                    ++sizes.back();
                    for (int d = 0; d < 4; ++d) {
                        const int nr = qr + rowStep[static_cast<std::size_t>(d)];
                        const int nc = qc + columnStep[static_cast<std::size_t>(d)];
                        if (isOpen(rows, nr, nc) && component[nr][nc] < 0 && use(qr, qc, d)) {
                            component[nr][nc] = id;
                            queue.push_back({nr, nc});
                        }
                    }
                }
            }
        }
    };

    if (total == 0) {
        result.outcome = Outcome::contradiction;
        return result;
    }
    std::vector<std::vector<int>> component;
    std::vector<int> sizes;
    for (bool changed = true; changed;) {
        changed = false;
        ++result.rounds;
        localPasses(rows, domains);
        if (anyEmpty(rows, domains)) {
            result.outcome = Outcome::contradiction;
            return result;
        }
        auto connected = [&](int r, int c, int d) { return possible(r, c, d) && all(r, c, d); };
        label(connected, component, sizes);
        std::vector<int> edges(sizes.size(), 0);
        for (int r = 0; r < height; ++r) {
            for (int c = 0; c < width; ++c) {
                for (const int d : {1, 2}) { // east, south
                    if (isOpen(rows, r, c) && connected(r, c, d)) {
                        ++edges[static_cast<std::size_t>(component[r][c])];
                    }
                }
            }
        }
        for (std::size_t id = 0; id < sizes.size(); ++id) {
            if (edges[id] >= sizes[id] && sizes[id] < total) { // max degree 2: a cycle missing tiles
                result.outcome = Outcome::contradiction;
                return result;
            }
        }
        for (int r = 0; r < height; ++r) {
            for (int c = 0; c < width; ++c) {
                for (const int d : {1, 2}) {
                    const int nr = r + rowStep[static_cast<std::size_t>(d)];
                    const int nc = c + columnStep[static_cast<std::size_t>(d)];
                    if (isOpen(rows, r, c) && possible(r, c, d) && !connected(r, c, d) &&
                        component[r][c] == component[nr][nc] && sizes[static_cast<std::size_t>(component[r][c])] < total) {
                        for (int s = 0; s < 6; ++s) {
                            if (shapeConnects(s, d)) {
                                domains[r][c] &= ~(1u << s);
                            }
                            if (shapeConnects(s, (d + 2) % 4)) {
                                domains[nr][nc] &= ~(1u << s);
                            }
                        }
                        changed = true;
                    }
                }
            }
        }
    }

    result.rows = knownRows(rows, domains);
    if (referenceIsCircuit(result.rows)) {
        result.outcome = Outcome::complete;
        return result;
    }
    label(possible, component, sizes);
    result.outcome = sizes.size() == 1 ? Outcome::unresolved : Outcome::contradiction;
    return result;
}

// Every single circuit consistent with the board (up to `limit`), by backtracking in row-major
// order: each tile must agree with its north and west neighbors and not lead off the board or into
// an obstruction.
std::vector<std::vector<std::string>> enumerateCircuits(const std::vector<std::string>& rows, std::size_t limit) {
    const int height = static_cast<int>(rows.size());
    const int width = static_cast<int>(rows[0].size());
    std::vector<std::string> board = rows;
    std::vector<std::vector<std::string>> found;
    auto connects = [&](int r, int c, int d) {
        for (const ReferenceShape& shape : referenceShapes) {
            if (shape.symbol == board[r][c]) {
                return shape.letters.find(directionLetters[static_cast<std::size_t>(d)]) != std::string_view::npos;
            }
        }
        return false;
    };
    auto fits = [&](int r, int c) {
        for (int d = 0; d < 4; ++d) {
            const int nr = r + rowStep[static_cast<std::size_t>(d)];
            const int nc = c + columnStep[static_cast<std::size_t>(d)];
            if (!isOpen(board, nr, nc)) {
                if (connects(r, c, d)) {
                    return false;
                }
            } else if ((d == 0 || d == 3) && connects(r, c, d) != connects(nr, nc, (d + 2) % 4)) {
                return false; // north and west neighbors are already assigned
            }
        }
        return true;
    };
    auto search = [&](auto&& self, int index) -> void {
        if (found.size() >= limit) {
            return;
        }
        if (index == height * width) {
            if (referenceIsCircuit(board)) {
                found.push_back(board);
            }
            return;
        }
        const int r = index / width;
        const int c = index % width;
        if (rows[r][c] == '#') {
            self(self, index + 1);
        } else if (rows[r][c] != '.') {
            if (fits(r, c)) {
                self(self, index + 1);
            }
        } else {
            for (const ReferenceShape& shape : referenceShapes) {
                board[r][c] = shape.symbol;
                if (fits(r, c)) {
                    self(self, index + 1);
                }
            }
            board[r][c] = '.';
        }
    };
    search(search, 0);
    return found;
}

int openTiles(const std::vector<std::string>& rows) {
    int open = 0;
    for (const std::string& row : rows) {
        open += static_cast<int>(std::count_if(row.begin(), row.end(), [](char symbol) { return symbol != '#'; }));
    }
    return open;
}

// Every tile known in `partial` agrees with `complete`.
bool agrees(const std::vector<std::string>& partial, const std::vector<std::string>& complete) {
    for (std::size_t r = 0; r < partial.size(); ++r) {
        for (std::size_t c = 0; c < partial[r].size(); ++c) {
            if (partial[r][c] != '.' && partial[r][c] != complete[r][c]) {
                return false;
            }
        }
    }
    return true;
}

// A random board whose open tiles form one circuit: a random spanning tree over 2 x 2 rings (each
// tree edge flips the square straddling two rings, merging them), then random square flips kept
// only while the board remains a single circuit. Tiles outside the chosen rings are obstructions.
// Returns an empty vector if no ring was chosen.
std::vector<std::string> randomCircuitBoard(std::mt19937_64& generator, int height, int width) {
    const int blockRows = height / 2;
    const int blockColumns = width / 2;
    std::vector<int> chosen(static_cast<std::size_t>(blockRows * blockColumns), 0);
    std::vector<int> candidates;
    for (int b = 0; b < blockRows * blockColumns; ++b) {
        if (generator() % 8 != 0) {
            chosen[static_cast<std::size_t>(b)] = 1;
            candidates.push_back(b);
        }
    }
    if (candidates.empty()) {
        return {};
    }
    // Keep only the rings connected to one random ring.
    std::vector<int> inTree(chosen.size(), 0);
    std::vector<int> queue{candidates[generator() % candidates.size()]};
    inTree[static_cast<std::size_t>(queue[0])] = 1;
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const int b = queue[head];
        const int br = b / blockColumns;
        const int bc = b % blockColumns;
        for (int d = 0; d < 4; ++d) {
            const int nr = br + rowStep[static_cast<std::size_t>(d)];
            const int nc = bc + columnStep[static_cast<std::size_t>(d)];
            const int n = nr * blockColumns + nc;
            if (nr >= 0 && nc >= 0 && nr < blockRows && nc < blockColumns && chosen[static_cast<std::size_t>(n)] != 0 &&
                inTree[static_cast<std::size_t>(n)] == 0) {
                inTree[static_cast<std::size_t>(n)] = 1;
                queue.push_back(n);
            }
        }
    }

    std::vector<std::vector<bool>> horizontal(static_cast<std::size_t>(height), std::vector<bool>(static_cast<std::size_t>(width)));
    std::vector<std::vector<bool>> vertical = horizontal;
    std::vector<std::string> rows(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '#'));
    for (const int b : queue) {
        const int r = 2 * (b / blockColumns);
        const int c = 2 * (b % blockColumns);
        horizontal[r][c] = horizontal[r + 1][c] = vertical[r][c] = vertical[r][c + 1] = true;
        rows[r][c] = rows[r][c + 1] = rows[r + 1][c] = rows[r + 1][c + 1] = '.';
    }

    // Random spanning tree (random edge order, merging only different rings).
    std::vector<std::pair<int, int>> pairs;
    for (const int b : queue) {
        if (b % blockColumns + 1 < blockColumns && inTree[static_cast<std::size_t>(b + 1)] != 0) {
            pairs.push_back({b, b + 1});
        }
        if (b / blockColumns + 1 < blockRows && inTree[static_cast<std::size_t>(b + blockColumns)] != 0) {
            pairs.push_back({b, b + blockColumns});
        }
    }
    for (std::size_t i = pairs.size(); i > 1; --i) {
        std::swap(pairs[i - 1], pairs[generator() % i]);
    }
    std::vector<int> ring(chosen.size());
    for (std::size_t b = 0; b < ring.size(); ++b) {
        ring[b] = static_cast<int>(b);
    }
    for (const auto& [a, b] : pairs) {
        const int ringA = ring[static_cast<std::size_t>(a)];
        const int ringB = ring[static_cast<std::size_t>(b)];
        if (ringA == ringB) {
            continue;
        }
        for (int& value : ring) {
            value = value == ringB ? ringA : value;
        }
        const int r = 2 * (a / blockColumns);
        const int c = 2 * (a % blockColumns);
        if (a / blockColumns == b / blockColumns) { // side by side: square at rows r..r+1, columns c+1..c+2
            vertical[r][c + 1] = vertical[r][c + 2] = false;
            horizontal[r][c + 1] = horizontal[r + 1][c + 1] = true;
        } else { // square at rows r+1..r+2, columns c..c+1
            horizontal[r + 1][c] = horizontal[r + 2][c] = false;
            vertical[r + 1][c] = vertical[r + 1][c + 1] = true;
        }
    }

    auto symbols = [&]() {
        std::vector<std::string> result = rows;
        for (int r = 0; r < height; ++r) {
            for (int c = 0; c < width; ++c) {
                if (rows[r][c] == '#') {
                    continue;
                }
                std::string letters;
                if (r > 0 && vertical[r - 1][c]) letters += 'N';
                if (horizontal[r][c]) letters += 'E';
                if (vertical[r][c]) letters += 'S';
                if (c > 0 && horizontal[r][c - 1]) letters += 'W';
                for (const ReferenceShape& shape : referenceShapes) {
                    if (letters.size() == 2 && shape.letters.find(letters[0]) != std::string_view::npos &&
                        shape.letters.find(letters[1]) != std::string_view::npos) {
                        result[r][c] = shape.symbol;
                    }
                }
            }
        }
        return result;
    };

    const int flips = height * width * static_cast<int>(generator() % 4);
    for (int i = 0; i < flips; ++i) {
        const int r = static_cast<int>(generator() % static_cast<unsigned>(height - 1));
        const int c = static_cast<int>(generator() % static_cast<unsigned>(width - 1));
        if (rows[r][c] == '#' || rows[r][c + 1] == '#' || rows[r + 1][c] == '#' || rows[r + 1][c + 1] == '#') {
            continue;
        }
        const bool across = horizontal[r][c] && horizontal[r + 1][c];
        const bool down = vertical[r][c] && vertical[r][c + 1];
        if (!((across && !vertical[r][c] && !vertical[r][c + 1]) || (down && !horizontal[r][c] && !horizontal[r + 1][c]))) {
            continue;
        }
        auto flip = [&] {
            const bool wasAcross = horizontal[r][c];
            horizontal[r][c] = horizontal[r + 1][c] = !wasAcross;
            vertical[r][c] = vertical[r][c + 1] = wasAcross;
        };
        flip();
        if (!referenceIsCircuit(symbols())) {
            flip(); // it split the circuit: undo
        }
    }
    return symbols();
}

void testPart2Examples() {
    const Board board1 = parseText(example1);
    const day09::CircuitSolution solution1 = solveCircuit(board1);
    CHECK(solution1.status == CircuitStatus::complete && render(solution1.board) == full1);
    CHECK(solution1.circuit.traceTiles == 34 && solution1.circuit.circuitLength == 34);
    CHECK(solution1.circuit.forbiddenEdges > 0 && solution1.circuit.rounds >= 2);
    CHECK(day09::part2(board1) == 662985);
    CHECK(day09::validateCircuit(board1, solution1.board).printTime == 662985);
    CHECK(solution1.certificate.length == 34 && solution1.certificate.printTime == 662985);

    const Board board2 = parseText(example2);
    const day09::CircuitSolution solution2 = solveCircuit(board2);
    CHECK(solution2.status == CircuitStatus::complete && solution2.board == board2); // already complete
    CHECK(solution2.circuit.rounds == 1 && solution2.circuit.forbiddenEdges == 0 && solution2.circuit.circuitLength == 8);
    CHECK(day09::part2(board2) == 50104);

    const Board board3 = parseText(example3);
    const day09::CircuitSolution solution3 = solveCircuit(board3);
    CHECK(solution3.status == CircuitStatus::complete && render(solution3.board) == full3);
    CHECK(solution3.circuit.circuitLength == 98);
    CHECK(solution3.circuit.rounds >= 3); // local and cycle deductions alternate several times
    CHECK(day09::part2(board3) == 2663193);

    // Part 1 is unchanged by Part 2.
    CHECK(day09::part1(board1) == 290521 && day09::part1(board2) == 50104 && day09::part1(board3) == 1853455);
    CHECK(render(repair(board1)) == repaired1 && render(repair(board3)) == repaired3);

    for (const std::string_view text : {example1, example2, example3}) {
        const ReferenceCircuit reference = referenceCircuit(rowsOf(parseText(text)));
        CHECK(reference.outcome == Outcome::complete && joinRows(reference.rows) == render(solveCircuit(parseText(text)).board));
        CHECK(referencePrintTime(reference.rows) == day09::part2(parseText(text)));
    }
}

void testCycleRule() {
    auto contains = [](const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; };
    auto circuitError = [](std::string_view text) -> std::string {
        try {
            (void)solveCircuit(parseText(text));
        } catch (const Contradiction& error) {
            return error.what();
        }
        return "";
    };

    // Two completed circuits: valid in Part 1, a contradiction in Part 2.
    const Board twoRings = parseText("F7F7\nLJLJ\n");
    CHECK(repair(twoRings) == twoRings);
    CHECK(day09::part1(twoRings) == 5 + 7 * 1001 + 11 * 2 + 13 * 1002 + 5 * 2001 + 7 * 3001 + 11 * 2002 + 13 * 3002);
    CHECK(contains(circuitError("F7F7\nLJLJ\n"), "close a circuit that misses other tiles"));
    CHECK_THROWS(Contradiction, day09::part2(twoRings));

    // A cycle formed by original traces alone, found before any propagation.
    {
        const Board board = parseText("......\n.F7...\n.LJ...\n......\n");
        CHECK(repair(board).height == 4); // Part 1 accepts it
        TraceNetwork network(board);
        day09::CircuitStats stats;
        CHECK_THROWS(Contradiction, CycleRule(board).apply(network, stats));
        CHECK(contains(circuitError("......\n.F7...\n.LJ...\n......\n"), "close a circuit"));
    }

    // A cycle forced by local propagation: each region becomes a 2 x 2 ring.
    {
        const Board board = parseText("..#..\n..#..\n");
        TraceNetwork network(board);
        day09::CircuitStats stats;
        CHECK(CycleRule(board).apply(network, stats) == 0); // nothing connected yet
        CHECK(render(repair(board)) == "F7#F7\nLJ#LJ\n");
        CHECK(contains(circuitError("..#..\n..#..\n"), "close a circuit that misses other tiles"));
    }

    // Premature-cycle edges that must be forbidden: each 2 x 2 half would close on its own.
    {
        const Board board = parseText("....\n....\n");
        CHECK(render(repair(board)) == "F..7\nL..J\n"); // Part 1 leaves it ambiguous
        TraceNetwork network(board);
        network.propagate();
        day09::CircuitStats stats;
        CHECK(CycleRule(board).apply(network, stats) == 2);
        CHECK(network.edge(0, 1, south) == EdgeState::disconnected && network.edge(0, 2, south) == EdgeState::disconnected);
        CHECK(stats.forbiddenEdges == 2 && stats.unions == 6); // two 3-edge paths
        network.propagate();
        CHECK(render(network.reconstruct()) == "F--7\nL--J\n");
        CHECK(consistentFixedPoint(network, board));
        const day09::CircuitSolution solution = solveCircuit(board);
        CHECK(solution.status == CircuitStatus::complete && render(solution.board) == "F--7\nL--J\n");
        CHECK(solution.circuit.rounds == 2 && solution.circuit.forbiddenEdges == 2);
        CHECK(solution.propagation.externallyDisconnected == 2 && solution.propagation.unknownEdges() == 0);
    }

    // The edge closing the final circuit stays allowed: before propagation, (1, 0)-(1, 1) joins
    // the two ends of a path through all four tiles. Obstructions do not count as circuit tiles.
    for (const std::string_view text : {std::string_view("F7\n..\n"), std::string_view("F7#\n..#\n###\n")}) {
        const Board board = parseText(text);
        const CycleRule rule(board);
        CHECK(rule.traceTiles() == 4);
        TraceNetwork network(board);
        day09::CircuitStats stats;
        CHECK(rule.apply(network, stats) == 0);
        CHECK(network.edge(1, 0, east) == EdgeState::unknown);
        network.propagate();
        CHECK(network.edge(1, 0, east) == EdgeState::connected);
        CHECK(day09::part2(board) == 5 + 7 * 1001 + 11 * 2 + 13 * 1002);
    }
    CHECK(CycleRule(parseText(example1)).traceTiles() == 34);
    CHECK(CycleRule(parseText("#.#\n...\n#.#\n")).traceTiles() == 5);

    // Rectangular boards: Part 2 completes what Part 1 leaves open, in both orientations.
    CHECK(render(repair(parseText("......\n......\n"))) == "F....7\nL....J\n");
    CHECK(render(solveCircuit(parseText("......\n......\n")).board) == "F----7\nL----J\n");
    CHECK(render(solveCircuit(parseText("..\n..\n..\n..\n..\n..\n")).board) == "F7\n||\n||\n||\n||\nLJ\n");

    // Underconstrained: a 4 x 4 board has six circuits; the deductions fix only the corners.
    {
        const Board board = parseText("....\n....\n....\n....\n");
        const day09::CircuitSolution solution = solveCircuit(board);
        CHECK(solution.status == CircuitStatus::unresolved && solution.circuit.circuitLength == 0);
        CHECK(render(solution.board) == "F..7\n....\n....\nL..J\n");
        CHECK_THROWS(day09::Unresolved, day09::part2(board));
        const auto circuits = enumerateCircuits(rowsOf(board), 100);
        CHECK(circuits.size() == 6);
        for (const auto& circuit : circuits) {
            CHECK(agrees(rowsOf(solution.board), circuit));
        }
        try {
            (void)day09::part2(board);
        } catch (const day09::Unresolved& error) {
            CHECK(contains(error.what(), "12 tiles remain undetermined"));
        }
    }

    // Impossible boards.
    CHECK_THROWS(Contradiction, solveCircuit(parseText("...\n...\n...\n"))); // odd tile count
    CHECK_THROWS(Contradiction, solveCircuit(parseText("#\n")));               // nothing to print
    CHECK(day09::part1(parseText("#\n")) == 0);
    CHECK_THROWS(Contradiction, solveCircuit(parseText(".\n")));
    // Two separate regions, each still ambiguous: only the final connectivity check proves it.
    CHECK(contains(circuitError("....#....\n....#....\n....#....\n....#....\n"), "cannot all be joined"));
    CHECK(contains(circuitError("....\n....\n####\n....\n....\n"), "misses other tiles")); // two forced rings
}

void testValidateCircuit() {
    auto error = [](std::string_view original, std::string_view repaired) -> std::string {
        try {
            (void)day09::validateCircuit(parseText(original), parseText(repaired));
        } catch (const std::logic_error& failure) {
            return failure.what();
        }
        return "";
    };
    auto contains = [](const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; };

    const day09::CircuitCheck certified = day09::validateCircuit(parseText("...\n.#.\n...\n"), parseText(example2));
    CHECK(certified.length == 8 && certified.printTime == 50104);
    CHECK(error("....\n....\n", "F--7\nL--J\n").empty());
    CHECK(contains(error("....\n", "F7LJ\n"), "leaves the board"));
    CHECK(contains(error("..\n..\n", "F7LJ\n"), "dimensions changed"));
    CHECK(contains(error("..\n..\n##\n", "F7\nLJ\n..\n"), "obstruction changed"));
    CHECK(contains(error("F7\nLJ\n", "F-\nLJ\n"), "original trace changed"));
    CHECK(contains(error("F7\n..\n", "F7\n..\n"), "unknown trace remains"));
    CHECK(contains(error("..\n..\n", "F-\nLJ\n"), "leaves the board"));
    CHECK(contains(error("...\n.#.\n...\n", "F7.\n|#|\nL-J\n"), "unknown trace remains"));
    CHECK(contains(error("...\n.#.\n...\n", "F77\n|#|\nL-J\n"), "enters an obstruction"));
    CHECK(contains(error("..\n..\n..\n", "F7\n|J\nLJ\n"), "not reciprocated"));
    CHECK(contains(error("....\n....\n", "F7F7\nLJLJ\n"), "more than one circuit"));
    CHECK(contains(error("##\n##\n", "##\n##\n"), "no traces"));
}

void testGeneratedCircuits() {
    std::mt19937_64 generator(2026);
    int complete = 0;
    int unresolved = 0;
    int enumerated = 0;
    std::array<int, 2> unresolvedCircuits{}; // enumerated unresolved boards with 1 or >= 2 circuits
    int maximumRounds = 0;
    for (int sample = 0; sample < 1500; ++sample) {
        const int height = 2 + static_cast<int>(generator() % 11);
        const int width = 2 + static_cast<int>(generator() % 11);
        const std::vector<std::string> circuit = randomCircuitBoard(generator, height, width);
        if (circuit.empty()) {
            continue;
        }
        CHECK(referenceIsCircuit(circuit));
        const Board circuitBoard = parseText(joinRows(circuit));
        CHECK(day09::part2(circuitBoard) == day09::printTime(circuitBoard)); // a complete circuit is accepted

        const std::array<unsigned, 4> hidePercent{20, 50, 80, 100};
        const unsigned hide = hidePercent[generator() % hidePercent.size()];
        std::vector<std::string> puzzle = circuit;
        for (std::string& row : puzzle) {
            for (char& symbol : row) {
                if (symbol != '#' && generator() % 100 < hide) {
                    symbol = '.';
                }
            }
        }
        const Board board = parseText(joinRows(puzzle));
        day09::CircuitSolution solution;
        try {
            solution = solveCircuit(board);
        } catch (const Contradiction&) {
            CHECK(false); // the circuit it came from is a solution
            continue;
        }
        const std::vector<std::string> rows = rowsOf(solution.board);
        CHECK(agrees(puzzle, rows));  // originals preserved
        CHECK(agrees(rows, circuit)); // every deduction is correct
        if (solution.status == CircuitStatus::complete) {
            ++complete;
            CHECK(rows == circuit); // a fully deduced circuit is the only one
            CHECK(referenceIsCircuit(rows));
            CHECK(day09::validateCircuit(board, solution.board).printTime == referencePrintTime(circuit));
        } else {
            ++unresolved;
            CHECK_THROWS(day09::Unresolved, day09::part2(board));
        }
        const ReferenceCircuit reference = referenceCircuit(puzzle);
        CHECK(reference.outcome == (solution.status == CircuitStatus::complete ? Outcome::complete : Outcome::unresolved));
        CHECK(reference.rows == rows);
        maximumRounds = std::max(maximumRounds, static_cast<int>(solution.circuit.rounds));

        if (openTiles(puzzle) <= 16) {
            ++enumerated;
            const auto circuits = enumerateCircuits(puzzle, 1000);
            CHECK(!circuits.empty());
            for (const auto& other : circuits) {
                CHECK(agrees(rows, other)); // sound: no circuit is excluded
            }
            CHECK(solution.status != CircuitStatus::complete || circuits.size() == 1);
            if (solution.status == CircuitStatus::unresolved && !circuits.empty()) {
                ++unresolvedCircuits[circuits.size() == 1 ? 0 : 1];
            }
        }
    }
    CHECK(complete > 200 && unresolved > 200 && enumerated > 100);
    CHECK(unresolvedCircuits[1] > 0); // left open because genuinely ambiguous
    CHECK(maximumRounds >= 4);
}

// Small arbitrary boards: production, reference and exhaustive enumeration agree on whether a
// circuit is impossible, deduced, or left open, and every deduction holds in every circuit.
void testRandomCircuitBoards() {
    std::mt19937_64 generator(77);
    const std::string_view symbols = ".....#|-F7LJ";
    std::array<int, 3> outcomes{};           // complete, unresolved, contradiction
    std::array<int, 3> unresolvedCircuits{}; // unresolved boards with 0, 1, >= 2 circuits
    for (int sample = 0; sample < 6000; ++sample) {
        const int height = 1 + static_cast<int>(generator() % 4);
        const int width = 1 + static_cast<int>(generator() % 4);
        std::vector<std::string> rows(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '.'));
        if (sample % 3 == 0) {
            for (std::string& row : rows) {
                for (char& symbol : row) {
                    symbol = symbols[generator() % symbols.size()];
                }
            }
        } else {
            std::vector<std::string> circuit = randomCircuitBoard(generator, height, width);
            if (circuit.empty()) {
                continue;
            }
            rows = circuit;
            for (std::size_t change = generator() % 2; change > 0; --change) {
                rows[generator() % rows.size()][generator() % rows[0].size()] = symbols[generator() % symbols.size()];
            }
            for (std::string& row : rows) {
                for (char& symbol : row) {
                    if (symbol != '#' && generator() % 3 != 0) {
                        symbol = '.';
                    }
                }
            }
        }

        Outcome outcome = Outcome::contradiction;
        std::vector<std::string> result;
        try {
            const day09::CircuitSolution solution = solveCircuit(parseText(joinRows(rows)));
            outcome = solution.status == CircuitStatus::complete ? Outcome::complete : Outcome::unresolved;
            result = rowsOf(solution.board);
        } catch (const Contradiction&) {
        }
        const ReferenceCircuit reference = referenceCircuit(rows);
        CHECK(outcome == reference.outcome);
        if (outcome != Outcome::contradiction && reference.outcome != Outcome::contradiction) {
            CHECK(result == reference.rows);
        }
        const auto circuits = enumerateCircuits(rows, 1000);
        if (outcome == Outcome::contradiction) {
            CHECK(circuits.empty());
        } else {
            for (const auto& circuit : circuits) {
                CHECK(agrees(result, circuit));
            }
            if (outcome == Outcome::complete) {
                CHECK(circuits.size() == 1 && circuits[0] == result);
            } else {
                ++unresolvedCircuits[std::min<std::size_t>(circuits.size(), 2)];
            }
        }
        ++outcomes[static_cast<std::size_t>(outcome)];
    }
    CHECK(outcomes[0] > 1000 && outcomes[1] > 10 && outcomes[2] > 1000);    CHECK(unresolvedCircuits[2] > 0); // genuinely ambiguous boards occur
}

} // namespace

int main() {
    try {
        testShapes();
        testExamples();
        testSmallBoards();
        testContradictions();
        testParsing();
        testScoring();
        testGenerated();
        testRandomBoards();
        testPart2Examples();
        testCycleRule();
        testValidateCircuit();
        testGeneratedCircuits();
        testRandomCircuitBoards();
    } catch (const std::exception& error) {
        std::cerr << "FAILED: unexpected exception: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All day09 tests passed\n";
    return EXIT_SUCCESS;
}
