#include "day12.hpp"

#include <charconv>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

// Day 12 has one computational part; the second star is the completion reward.
int main(int argc, char* argv[]) {
    if (argc != 2 && argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <input-file> [depth]\n";
        return EXIT_FAILURE;
    }

    try {
        unsigned depth = day12::part1Depth;
        if (argc == 3) {
            const std::string_view text = argv[2];
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), depth);
            if (error != std::errc{} || end != text.data() + text.size()) {
                throw std::invalid_argument("depth must be a non-negative integer");
            }
        }

        // Binary mode: the parser itself accepts LF and CRLF line endings.
        std::ifstream input(argv[1], std::ios::binary);
        if (!input) {
            throw std::runtime_error(std::string("cannot open input file: ") + argv[1]);
        }

        const day12::Workshop workshop = day12::parseWorkshop(input);
        const std::optional<day12::Distance> answer = day12::shortestCrossing(workshop, depth);
        if (!answer) {
            throw std::runtime_error("no walkable path connects the leftmost and rightmost columns");
        }
        std::cout << "Day 12 - Part 1: " << *answer << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
