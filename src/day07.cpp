#include "day07.hpp"

#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    if (argc != 2 && argc != 4) {
        std::cerr << "Usage: " << argv[0] << " <input-file> [<part-1-target> <part-2-target>]\n";
        return EXIT_FAILURE;
    }
    const std::string part1Target = argc == 4 ? argv[2] : "SHOVEL";
    const std::string part2Target = argc == 4 ? argv[3] : "X";

    try {
        std::ifstream input(argv[1]);
        if (!input) {
            throw std::runtime_error(std::string("cannot open input file: ") + argv[1]);
        }

        const day07::Document document = day07::parseDocument(input);
        const day07::Point part1 = day07::locate(document, part1Target);
        std::cout << "Day 7 - Part 1: " << part1 << '\n';

        const day07::RationalPoint part2 = day07::locateConstrained(document, part2Target);
        std::cout << "Day 7 - Part 2: " << part2 << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
