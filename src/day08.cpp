#include "day08.hpp"

#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " <input-file>\n";
        return EXIT_FAILURE;
    }

    try {
        std::ifstream input(argv[1]);
        if (!input) {
            throw std::runtime_error(std::string("cannot open input file: ") + argv[1]);
        }

        const day08::Puzzle puzzle = day08::parsePuzzle(input);
        const std::string part1 = day08::password(puzzle);
        const std::string part2 = day08::password(day08::part2Puzzle(puzzle));

        std::cout << "Day 8 - Part 1: " << part1 << '\n';
        std::cout << "Day 8 - Part 2: " << part2 << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
