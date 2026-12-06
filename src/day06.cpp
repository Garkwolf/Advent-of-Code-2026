#include "day06.hpp"

#include <charconv>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

// Actual puzzle anchors and target, used when none are given on the command line.
const std::vector<day06::Anchor> puzzleAnchors{{1, {47, 30}}, {2, {29, 59}}, {3, {56, 35}}};
constexpr day06::Id puzzleTarget = 2026;

template <typename Number>
Number parseNumber(std::string_view text, std::string_view argument) {
    Number number{};
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data(), last, number);
    if (error != std::errc{} || end != last) {
        throw std::invalid_argument("invalid argument \"" + std::string(argument) + "\"");
    }
    return number;
}

// "<id>:<x>,<y>", e.g. "1:47,30" or "7:-3,0".
day06::Anchor parseAnchor(std::string_view argument) {
    const std::size_t colon = argument.find(':');
    const std::size_t comma = argument.find(',', colon == std::string_view::npos ? 0 : colon);
    if (colon == std::string_view::npos || comma == std::string_view::npos) {
        throw std::invalid_argument("anchor \"" + std::string(argument) + "\" must look like <id>:<x>,<y>");
    }
    return {parseNumber<day06::Id>(argument.substr(0, colon), argument),
            {parseNumber<day06::Coordinate>(argument.substr(colon + 1, comma - colon - 1), argument),
             parseNumber<day06::Coordinate>(argument.substr(comma + 1), argument)}};
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 2 && argc < 4) {
        std::cerr << "Usage: " << argv[0] << " <input-file> [<target-id> <id>:<x>,<y> <id>:<x>,<y> ...]\n";
        return EXIT_FAILURE;
    }

    try {
        std::vector<day06::Anchor> anchors = puzzleAnchors;
        day06::Id target = puzzleTarget;
        if (argc > 2) {
            target = parseNumber<day06::Id>(argv[2], argv[2]);
            anchors.clear();
            for (int i = 3; i < argc; ++i) {
                anchors.push_back(parseAnchor(argv[i]));
            }
        }

        std::ifstream input(argv[1]);
        if (!input) {
            throw std::runtime_error(std::string("cannot open input file: ") + argv[1]);
        }

        const day06::Graph graph = day06::parseGraph(input);
        const day06::Id center = day06::findCenter(graph);
        const day06::Point position = day06::locate(graph, anchors, target);

        std::cout << "Day 6 - Part 1: " << center << '\n';
        std::cout << "Day 6 - Part 2: " << position.x << ',' << position.y << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
