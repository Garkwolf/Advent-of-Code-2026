#include "day01.hpp"

#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>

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
        const std::vector<day01::Id> ids = day01::parseIds(input);
        std::vector<day01::IdFrequency> frequencies = day01::countFrequencies(ids);

        std::cout << "Day 1 - Part 1: " << day01::solvePart1(frequencies) << '\n';
        std::cout << "Day 1 - Part 2: " << day01::solvePart2(frequencies) << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
