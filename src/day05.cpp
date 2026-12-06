#include "day05.hpp"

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

        const std::vector<day05::Button> buttons = day05::parseButtons(input);

        std::cout << "Day 5 - Part 1: " << day05::sumReachable(buttons, day05::part1MaxPresses) << '\n';
        std::cout << "Day 5 - Part 2: " << day05::sumReachableOnDisplay(buttons) << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
