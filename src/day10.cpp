#include "day10.hpp"

#include <cstdint>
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
        std::ifstream input(argv[1]);
        if (!input) {
            throw std::runtime_error(std::string("cannot open input file: ") + argv[1]);
        }

        const std::vector<day10::Region> regions = day10::parseRegions(input);
        const std::uint64_t part1 = day10::part1(regions);
        std::cout << "Day 10 - Part 1: " << part1 << '\n';
        const std::uint64_t part2 = day10::part2(regions);
        std::cout << "Day 10 - Part 2: " << part2 << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
