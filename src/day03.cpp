#include "day03.hpp"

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
        const day03::Grid grid = day03::parseGrid(input);
        if (grid.cells.empty()) {
            throw std::runtime_error("input is empty");
        }

        std::cout << "Day 3 - Part 1: " << day03::countTreeSquares(grid.cells, grid.width) << '\n';
        std::cout << "Day 3 - Part 2: " << day03::countAllTreeSquares(grid.cells, grid.width) << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
