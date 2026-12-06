#include "day02.hpp"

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

        // The program is a single whitespace-free token, optionally surrounded by whitespace.
        std::string program;
        if (!(input >> program)) {
            throw std::runtime_error("input is empty");
        }
        if (input >> std::ws; !input.eof()) {
            throw std::runtime_error("unexpected content after the program");
        }

        std::cout << "Day 2 - Part 1: " << day02::totalDistance(program) << '\n';
        std::cout << "Day 2 - Part 2: " << day02::rearrangedDistance(program) << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
