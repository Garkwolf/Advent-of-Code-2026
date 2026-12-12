"""Advent of Code 2026, Day 8: Word Pass (Python alternative to src/day08.hpp).

Step n (n = 1, 2, ...) reverses the n characters at 1-based positions n .. 2n-1 of the current
string and appends them. Each character is found by mapping its position backwards to the seed,
so the extended string is never built.

Positions are 1-based in the puzzle and 0-based ("index") everywhere else in this module.
"""

import re
import sys
from math import isqrt
from typing import NamedTuple

PART2_OFFSET = 100_000_000_000_000
LABELS = ("Seed: ", "Password start: ", "Password length: ")
NUMBER = re.compile(r"[0-9]+")
SEED = re.compile(r"[!-~]+")  # printable ASCII without spaces


class Puzzle(NamedTuple):
    seed: str
    start: int  # 1-based position of the password's first character
    length: int  # number of password characters


# ---- Parsing ----

def parse_puzzle(text: str) -> Puzzle:
    """Parse the three labelled lines; blank lines and a trailing carriage return are ignored."""
    values: list[str] = []
    for line_number, line in enumerate(text.split("\n"), start=1):
        line = line.removesuffix("\r")
        if not line:
            continue
        if len(values) == len(LABELS):
            raise ValueError(f"line {line_number}: unexpected extra line {line!r}")
        label = LABELS[len(values)]
        if not line.startswith(label):
            raise ValueError(f"line {line_number}: expected {label!r}... but got {line!r}")
        value = line[len(label):]
        if len(values) == 0 and not SEED.fullmatch(value):
            raise ValueError(f"line {line_number}: the seed must be non-empty printable ASCII without spaces")
        if len(values) > 0 and not NUMBER.fullmatch(value):
            raise ValueError(f"line {line_number}: expected an unsigned decimal number but got {value!r}")
        values.append(value)
    if len(values) < len(LABELS):
        raise ValueError(f"missing {LABELS[len(values)].rstrip(': ')!r} line")
    seed, start, length = values
    return Puzzle(seed, int(start), int(length))


# ---- Position mapping ----

def source_index(seed_length: int, index: int) -> int:
    """The index that generated character `index` (beyond the seed) was copied from.

    Block n starts at seed_length + T(n-1), T(m) = m(m+1)/2, so q = index - seed_length lies in
    block n exactly when T(n-1) <= q < T(n), i.e. (2n-1)^2 <= 8q+1 < (2n+1)^2. Its offset j in the
    block is the reverse of source indices n-1 .. 2n-2, so it came from 2n-2-j.
    """
    if not seed_length <= index:
        raise ValueError(f"index {index} is part of the seed (or negative)")
    if seed_length < 2 and index >= 2 * seed_length:
        # Step 2 would read a third character that a one-character seed never gets.
        raise ValueError(f"a seed of length {seed_length} only extends to {2 * seed_length} characters")
    q = index - seed_length
    n = (isqrt(8 * q + 1) + 1) // 2
    j = q - n * (n - 1) // 2
    return 2 * n - 2 - j


def char_at(seed: str, index: int) -> str:
    """The character at a 0-based index of the (conceptually infinite) extended seed."""
    if index < 0:
        raise ValueError(f"index {index} is negative")
    while index >= len(seed):
        index = source_index(len(seed), index)
    return seed[index]


# ---- Substring extraction ----

def substring(seed: str, first: int, length: int) -> str:
    """`length` characters of the extended seed starting at 0-based index `first`."""
    if length < 0:
        raise ValueError(f"length {length} is negative")
    if length > sys.maxsize:
        raise OverflowError(f"length {length} exceeds the largest Python string")
    return "".join(char_at(seed, index) for index in range(first, first + length))


# ---- Puzzle wrappers ----

def password(puzzle: Puzzle) -> str:
    """The password: positions start .. start+length-1 (1-based); start and length must be >= 1."""
    if not puzzle.seed:
        raise ValueError("the seed must not be empty")
    if puzzle.start < 1:
        raise ValueError("password start must be at least 1 (positions are 1-based)")
    if puzzle.length < 1:
        raise ValueError("password length must be at least 1")
    return substring(puzzle.seed, puzzle.start - 1, puzzle.length)


def part1(puzzle: Puzzle) -> str:
    return password(puzzle)


def part2(puzzle: Puzzle) -> str:
    """Part 2 moves the start by 10^14; the length is unchanged."""
    if puzzle.start < 1:
        raise ValueError("password start must be at least 1 (positions are 1-based)")
    return password(puzzle._replace(start=puzzle.start + PART2_OFFSET))


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(f"Usage: {argv[0]} <input-file>", file=sys.stderr)
        return 1
    try:
        # newline="" keeps line endings for the parser; non-ASCII bytes fail the seed or label check.
        with open(argv[1], encoding="ascii", errors="replace", newline="") as file:
            text = file.read()
        puzzle = parse_puzzle(text)
        answers = part1(puzzle), part2(puzzle)
    except (OSError, ValueError, OverflowError) as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1
    print(f"Day 8 - Part 1: {answers[0]}")
    print(f"Day 8 - Part 2: {answers[1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
