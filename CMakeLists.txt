cmake_minimum_required(VERSION 3.20)
project(AdventOfCode2026 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

enable_testing()

# Day 01
add_executable(day01 src/day01.cpp)
add_executable(day01_test tests/day01_test.cpp)
target_include_directories(day01_test PRIVATE src)

add_test(NAME day01_unit COMMAND day01_test)
add_test(NAME day01_example COMMAND day01 ${CMAKE_SOURCE_DIR}/tests/day01_example.txt)
set_tests_properties(day01_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 1 - Part 1: 186276[\r\n]+Day 1 - Part 2: 193050")
add_test(NAME day01_missing_input COMMAND day01 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day01_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 02
add_executable(day02 src/day02.cpp)
add_executable(day02_test tests/day02_test.cpp)
target_include_directories(day02_test PRIVATE src)

add_test(NAME day02_unit COMMAND day02_test)
add_test(NAME day02_example COMMAND day02 ${CMAKE_SOURCE_DIR}/tests/day02_example.txt)
set_tests_properties(day02_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 2 - Part 1: 16[\r\n]")
add_test(NAME day02_example2 COMMAND day02 ${CMAKE_SOURCE_DIR}/tests/day02_example2.txt)
set_tests_properties(day02_example2 PROPERTIES PASS_REGULAR_EXPRESSION "Day 2 - Part 2: 32[\r\n]")
add_test(NAME day02_missing_input COMMAND day02 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day02_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 03
add_executable(day03 src/day03.cpp)
add_executable(day03_test tests/day03_test.cpp)
target_include_directories(day03_test PRIVATE src)

add_test(NAME day03_unit COMMAND day03_test)
add_test(NAME day03_example COMMAND day03 ${CMAKE_SOURCE_DIR}/tests/day03_example.txt)
set_tests_properties(day03_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 3 - Part 1: 5[\r\n]")
add_test(NAME day03_example2 COMMAND day03 ${CMAKE_SOURCE_DIR}/tests/day03_example2.txt)
set_tests_properties(day03_example2 PROPERTIES PASS_REGULAR_EXPRESSION "Day 3 - Part 1: 1[\r\n]+Day 3 - Part 2: 5[\r\n]")
add_test(NAME day03_missing_input COMMAND day03 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day03_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 04
add_executable(day04 src/day04.cpp)
add_executable(day04_test tests/day04_test.cpp)
target_include_directories(day04_test PRIVATE src)

add_test(NAME day04_unit COMMAND day04_test)
add_test(NAME day04_example COMMAND day04 ${CMAKE_SOURCE_DIR}/tests/day04_example.txt)
set_tests_properties(day04_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 4 - Part 1: 16[\r\n]")
add_test(NAME day04_example2 COMMAND day04 ${CMAKE_SOURCE_DIR}/tests/day04_example2.txt)
set_tests_properties(day04_example2 PROPERTIES PASS_REGULAR_EXPRESSION "Day 4 - Part 2: 16[\r\n]")
add_test(NAME day04_missing_input COMMAND day04 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day04_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 05
add_executable(day05 src/day05.cpp)
add_executable(day05_test tests/day05_test.cpp)
target_include_directories(day05_test PRIVATE src)

add_test(NAME day05_unit COMMAND day05_test)
add_test(NAME day05_example COMMAND day05 ${CMAKE_SOURCE_DIR}/tests/day05_example.txt)
set_tests_properties(day05_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 5 - Part 1: 4268[\r\n]+Day 5 - Part 2: 35332647[\r\n]")
add_test(NAME day05_missing_input COMMAND day05 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day05_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 06
add_executable(day06 src/day06.cpp)
add_executable(day06_test tests/day06_test.cpp)
target_include_directories(day06_test PRIVATE src)

add_test(NAME day06_unit COMMAND day06_test)
# Part 2 needs the example's own anchors and target: <target-id> <id>:<x>,<y> ...
add_test(NAME day06_example COMMAND day06 ${CMAKE_SOURCE_DIR}/tests/day06_example.txt 7 1:11,20 2:10,22 3:12,20)
set_tests_properties(day06_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 6 - Part 1: 6[\r\n]+Day 6 - Part 2: 12,22[\r\n]")
add_test(NAME day06_invalid_anchor COMMAND day06 ${CMAKE_SOURCE_DIR}/tests/day06_example.txt 7 1:11 2:10,22)
set_tests_properties(day06_invalid_anchor PROPERTIES WILL_FAIL TRUE)
add_test(NAME day06_missing_input COMMAND day06 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day06_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 07
add_executable(day07 src/day07.cpp)
add_executable(day07_test tests/day07_test.cpp)
target_include_directories(day07_test PRIVATE src)

add_test(NAME day07_unit COMMAND day07_test)
# Optional <part-1-target> <part-2-target>: the examples use other names than SHOVEL and X.
add_test(NAME day07_example COMMAND day07 ${CMAKE_SOURCE_DIR}/tests/day07_example.txt SHOVEL SHOVEL)
set_tests_properties(day07_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 7 - Part 1: 10185,13797[\r\n]+Day 7 - Part 2: 10185,13797[\r\n]")
add_test(NAME day07_example2 COMMAND day07 ${CMAKE_SOURCE_DIR}/tests/day07_example2.txt M A)
set_tests_properties(day07_example2 PROPERTIES PASS_REGULAR_EXPRESSION "Day 7 - Part 1: 10,20[\r\n]+Day 7 - Part 2: 8,23[\r\n]")
add_test(NAME day07_undetermined COMMAND day07 ${CMAKE_SOURCE_DIR}/tests/day07_example.txt SHOVEL G)
set_tests_properties(day07_undetermined PROPERTIES WILL_FAIL TRUE)
add_test(NAME day07_missing_input COMMAND day07 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day07_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 08
add_executable(day08 src/day08.cpp)
add_executable(day08_test tests/day08_test.cpp)
target_include_directories(day08_test PRIVATE src)

add_test(NAME day08_unit COMMAND day08_test)
add_test(NAME day08_example COMMAND day08 ${CMAKE_SOURCE_DIR}/tests/day08_example.txt)
set_tests_properties(day08_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 8 - Part 1: dceacbed[\r\n]+Day 8 - Part 2: edebcaac[\r\n]")
add_test(NAME day08_missing_input COMMAND day08 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day08_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 09
add_executable(day09 src/day09.cpp)
add_executable(day09_test tests/day09_test.cpp)
target_include_directories(day09_test PRIVATE src)

add_test(NAME day09_unit COMMAND day09_test)
add_test(NAME day09_example COMMAND day09 ${CMAKE_SOURCE_DIR}/tests/day09_example.txt)
set_tests_properties(day09_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 9 - Part 1: 290521[\r\n]+Day 9 - Part 2: 662985[\r\n]")
add_test(NAME day09_example2 COMMAND day09 ${CMAKE_SOURCE_DIR}/tests/day09_example2.txt)
set_tests_properties(day09_example2 PROPERTIES PASS_REGULAR_EXPRESSION "Day 9 - Part 1: 50104[\r\n]+Day 9 - Part 2: 50104[\r\n]")
add_test(NAME day09_example3 COMMAND day09 ${CMAKE_SOURCE_DIR}/tests/day09_example3.txt)
set_tests_properties(day09_example3 PROPERTIES PASS_REGULAR_EXPRESSION "Day 9 - Part 1: 1853455[\r\n]+Day 9 - Part 2: 2663193[\r\n]")
# A 4 x 4 board has six circuits: Part 2 must report it as unresolved instead of guessing.
add_test(NAME day09_ambiguous COMMAND day09 ${CMAKE_SOURCE_DIR}/tests/day09_ambiguous.txt)
set_tests_properties(day09_ambiguous PROPERTIES PASS_REGULAR_EXPRESSION "no unique circuit could be deduced: 12 tiles remain undetermined")
add_test(NAME day09_ambiguous_exit_code COMMAND day09 ${CMAKE_SOURCE_DIR}/tests/day09_ambiguous.txt)
set_tests_properties(day09_ambiguous_exit_code PROPERTIES WILL_FAIL TRUE)
add_test(NAME day09_missing_input COMMAND day09 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day09_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 10
add_executable(day10 src/day10.cpp)
add_executable(day10_test tests/day10_test.cpp)
target_include_directories(day10_test PRIVATE src)

add_test(NAME day10_unit COMMAND day10_test)
add_test(NAME day10_example COMMAND day10 ${CMAKE_SOURCE_DIR}/tests/day10_example.txt)
set_tests_properties(day10_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 10 - Part 1: 48384[\r\n]+Day 10 - Part 2: 11424[\r\n]")
add_test(NAME day10_missing_input COMMAND day10 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day10_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 11
add_executable(day11 src/day11.cpp)
add_executable(day11_test tests/day11_test.cpp)
target_include_directories(day11_test PRIVATE src)

add_test(NAME day11_unit COMMAND day11_test)
add_test(NAME day11_example COMMAND day11 ${CMAKE_SOURCE_DIR}/tests/day11_example.txt)
set_tests_properties(day11_example PROPERTIES PASS_REGULAR_EXPRESSION "Day 11 - Part 1: 3545[\r\n]+Day 11 - Part 2: 40[\r\n]")
add_test(NAME day11_missing_input COMMAND day11 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day11_missing_input PROPERTIES WILL_FAIL TRUE)

# Day 12 (one computational part; the second star is the completion reward)
add_executable(day12 src/day12.cpp)
add_executable(day12_test tests/day12_test.cpp)
target_include_directories(day12_test PRIVATE src)

add_test(NAME day12_unit COMMAND day12_test)
add_test(NAME day12_example COMMAND day12 ${CMAKE_SOURCE_DIR}/tests/day12_example.txt)
set_tests_properties(day12_example PROPERTIES PASS_REGULAR_EXPRESSION "^Day 12 - Part 1: 19472200[\r\n]+$")
add_test(NAME day12_example_depth1 COMMAND day12 ${CMAKE_SOURCE_DIR}/tests/day12_example.txt 1)
set_tests_properties(day12_example_depth1 PROPERTIES PASS_REGULAR_EXPRESSION "^Day 12 - Part 1: 40[\r\n]+$")
add_test(NAME day12_missing_input COMMAND day12 ${CMAKE_SOURCE_DIR}/tests/does_not_exist.txt)
set_tests_properties(day12_missing_input PROPERTIES WILL_FAIL TRUE)
