#include "day04.hpp"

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

        const day04::Document document = day04::parseDocument(input);

        std::cout << "Day 4 - Part 1: " << day04::sumLineMinimumPeriods(document) << '\n';
        std::cout << "Day 4 - Part 2: " << day04::minimumPeriod(document.barcode) << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
