#include "day11.hpp"

#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " <input-file>\n";
        return EXIT_FAILURE;
    }

    try {
        // Binary mode: the parser itself accepts LF and CRLF line endings.
        std::ifstream input(argv[1], std::ios::binary);
        if (!input) {
            throw std::runtime_error(std::string("cannot open input file: ") + argv[1]);
        }

        const std::vector<day11::Instruction> program = day11::parseProgram(input);

        std::cout << "Day 11 - Part 1: " << day11::part1(program) << '\n';
        std::cout << "Day 11 - Part 2: " << day11::part2(program) << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
