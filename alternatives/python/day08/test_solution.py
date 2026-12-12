"""Tests for solution.py. Run from this directory: python -m unittest -v"""

import contextlib
import io
import math
import random
import unittest
from pathlib import Path

import solution
from solution import PART2_OFFSET, Puzzle, char_at, parse_puzzle, part1, part2, password, source_index, substring

REPOSITORY = Path(__file__).resolve().parents[3]
EXAMPLE = REPOSITORY / "tests" / "day08_example.txt"
ACTUAL_INPUT = REPOSITORY / "inputs" / "day08.txt"  # personal input, git-ignored; tests skip without it
UINT64_MAX = 2**64 - 1


# ---- Independent references (they share no code with solution.py) ----

def naive_extend(seed: str, required: int) -> str | None:
    """Direct generation until at least `required` characters; None if a source range is missing."""
    text, n = seed, 1
    while len(text) < required:
        if len(text) < 2 * n - 1:
            return None
        text += text[n - 1:2 * n - 1][::-1]
        n += 1
    return text


def naive_substring(seed: str, first: int, length: int) -> str | None:
    text = naive_extend(seed, first + length)
    return None if text is None else text[first:first + length]


def triangle(m: int) -> int:
    return m * (m + 1) // 2


def reference_block(seed_length: int, index: int) -> tuple[int, int]:
    """(n, start of block n) for an index beyond the seed, by exponential and binary search."""
    q = index - seed_length
    high = 1
    while triangle(high) <= q:
        high *= 2
    low = 1
    while low < high:  # smallest n with T(n) > q
        middle = (low + high) // 2
        if triangle(middle) > q:
            high = middle
        else:
            low = middle + 1
    return low, seed_length + triangle(low - 1)


def reference_chain(seed: str, index: int) -> list[int]:
    """Every index a lookup visits; block n holds source indices 2n-2 down to n-1."""
    chain = [index]
    while index >= len(seed):
        n, block_start = reference_block(len(seed), index)
        index = (2 * n - 2) - (index - block_start)
        assert index < block_start, "source not yet generated"
        chain.append(index)
    return chain


def reference_substring(seed: str, first: int, length: int) -> str:
    return "".join(seed[reference_chain(seed, index)[-1]] for index in range(first, first + length))


def random_seed(generator: random.Random, minimum_length: int = 2) -> str:
    alphabet = "abcdefghijklmnopqrstuvwxyz"[:generator.randint(1, 26)]  # small alphabets repeat letters
    return "".join(generator.choice(alphabet) for _ in range(generator.randint(minimum_length, 12)))


# ---- Tests ----

class ExampleTests(unittest.TestCase):
    def test_generated_strings(self) -> None:
        generated = ["abcde", "abcdea", "abcdeacb", "abcdeacbedc", "abcdeacbedccaed"]
        for text in generated:
            self.assertEqual(naive_extend("abcde", len(text)), text)
            self.assertEqual(substring("abcde", 0, len(text)), text)

    def test_official_example(self) -> None:
        puzzle = parse_puzzle(EXAMPLE.read_text())
        self.assertEqual(puzzle, Puzzle("abcde", 60, 8))
        self.assertEqual(part1(puzzle), "dceacbed")
        self.assertEqual(part2(puzzle), "edebcaac")
        self.assertEqual(naive_substring("abcde", 59, 8), "dceacbed")
        self.assertEqual(reference_substring("abcde", 59 + PART2_OFFSET, 8), "edebcaac")

    def test_command_line(self) -> None:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            self.assertEqual(solution.main(["solution.py", str(EXAMPLE)]), 0)
        self.assertEqual(output.getvalue(), "Day 8 - Part 1: dceacbed\nDay 8 - Part 2: edebcaac\n")
        with contextlib.redirect_stderr(io.StringIO()) as errors:
            self.assertEqual(solution.main(["solution.py"]), 1)
            self.assertEqual(solution.main(["solution.py", str(REPOSITORY / "tests" / "does_not_exist.txt")]), 1)
        self.assertIn("Usage:", errors.getvalue())
        self.assertIn("Error:", errors.getvalue())


class MappingTests(unittest.TestCase):
    def test_block_boundaries(self) -> None:
        for seed_length in (2, 3, 5, 8, 13):
            for n in range(1, 3001):
                first = seed_length + triangle(n - 1)  # q = T(n-1)
                last = seed_length + triangle(n) - 1  # q = T(n) - 1
                self.assertEqual(source_index(seed_length, first), 2 * n - 2)  # first of block: end of source
                self.assertEqual(source_index(seed_length, last), n - 1)  # last of block: start of source
                self.assertEqual(reference_block(seed_length, first), (n, first))
                self.assertEqual(reference_block(seed_length, last), (n, first))
                if n > 1:  # just before the boundary belongs to block n-1
                    self.assertEqual(source_index(seed_length, first - 1), n - 2)

    def test_every_character_against_explicit_strings(self) -> None:
        generator = random.Random(88)
        compared = 0
        for _ in range(150):
            seed = random_seed(generator)
            text = naive_extend(seed, generator.randint(2000, 5000))
            self.assertEqual(substring(seed, 0, len(text)), text)
            compared += len(text)
        self.assertGreater(compared, 300_000)

    def test_chains_shrink_into_the_source_interval(self) -> None:
        generator = random.Random(3)
        longest = 0
        for _ in range(2000):
            seed = random_seed(generator)
            index = generator.randrange(len(seed), 2**generator.randint(4, 400))
            chain = reference_chain(seed, index)
            longest = max(longest, len(chain) - 1)
            for current, following in zip(chain, chain[1:]):
                n, block_start = reference_block(len(seed), current)
                self.assertEqual(source_index(len(seed), current), following)
                self.assertTrue(n - 1 <= following <= 2 * n - 2 and following < block_start)
            self.assertEqual(char_at(seed, index), seed[chain[-1]])
        self.assertGreaterEqual(longest, 8)  # many multi-step chains

    def test_rejected_indices(self) -> None:
        with self.assertRaisesRegex(ValueError, "part of the seed"):
            source_index(5, 4)  # inside the seed (rejected before any square root)
        with self.assertRaises(ValueError):
            char_at("abcde", -1)
        with self.assertRaises(ValueError):
            char_at("", 0)


class SubstringTests(unittest.TestCase):
    def test_ranges_against_explicit_strings(self) -> None:
        seed = "abcde"
        self.assertEqual(password(Puzzle(seed, 1, 5)), "abcde")  # the seed
        self.assertEqual(password(Puzzle(seed, 4, 4)), "deac")  # across the seed boundary
        for n in range(1, 80):
            first = len(seed) + triangle(n - 1)
            for start, length in ((first, n), (first - 1, 2), (first - 2, n + 4), (first + n - 1, 2 * n + 3)):
                self.assertEqual(substring(seed, start, length), naive_substring(seed, start, length))
        self.assertEqual(substring(seed, 2, 2000), naive_substring(seed, 2, 2000))  # many blocks

    def test_seed_lengths(self) -> None:
        self.assertEqual(password(Puzzle("aaaa", 1, 300)), "a" * 300)
        self.assertEqual(password(Puzzle("xy", 1, 10)), "xyxxyyxxxy")
        self.assertEqual(password(Puzzle("A1!~", 1, 64)), naive_substring("A1!~", 0, 64))  # printable ASCII
        for length in range(2, 30):
            seed = "".join(chr(ord("a") + i % 26) for i in range(length))
            self.assertEqual(substring(seed, 0, 1500), naive_extend(seed, 1500)[:1500])

    def test_single_character_seed(self) -> None:
        self.assertEqual(password(Puzzle("z", 1, 2)), "zz")  # "z" -> "zz", then step 2 needs a third character
        self.assertIsNone(naive_extend("z", 3))
        for start, length in ((3, 1), (1, 3), (2**70, 1)):
            with self.assertRaises(ValueError):
                password(Puzzle("z", start, length))
        for index in range(2, 2000):
            with self.assertRaises(ValueError):
                char_at("z", index)

    def test_zero_length_and_invalid_requests(self) -> None:
        self.assertEqual(substring("abcde", 7, 0), "")  # internal helper: empty range
        with self.assertRaisesRegex(ValueError, "1-based"):
            password(Puzzle("abcde", 0, 1))  # rejected as a puzzle position, not as a negative index
        for puzzle in (Puzzle("abcde", 1, 0), Puzzle("abcde", 0, 1), Puzzle("abcde", -3, 1), Puzzle("", 1, 1)):
            with self.assertRaises(ValueError):
                password(puzzle)  # the puzzle contract: start >= 1, length >= 1, non-empty seed
        with self.assertRaises(ValueError):
            substring("abcde", 0, -1)
        with self.assertRaises(OverflowError):
            substring("abcde", 0, 2**63)

    def test_generated_cases(self) -> None:
        generator = random.Random(8)
        for _ in range(400):
            seed = random_seed(generator, minimum_length=1)
            start, length = generator.randint(1, 4000), generator.randint(1, 150)
            expected = naive_substring(seed, start - 1, length)
            if expected is None:
                self.assertEqual(len(seed), 1)  # only one-character seeds run out of source characters
                with self.assertRaises(ValueError):
                    password(Puzzle(seed, start, length))
            else:
                self.assertEqual(password(Puzzle(seed, start, length)), expected)


class LargeNumberTests(unittest.TestCase):
    def test_uint64_limit(self) -> None:
        # Values from the C++ tests (verified there independently).
        self.assertEqual(password(Puzzle("abcde", UINT64_MAX - 7, 8)), "edeacced")
        self.assertEqual(password(Puzzle("ab", UINT64_MAX - 3, 4)), "aaab")
        self.assertEqual(password(Puzzle("vnjqwtdb", UINT64_MAX - 15, 16)), "djqwnjdbvqwtdjqw")
        self.assertEqual(password(Puzzle("abcde", 100_000_012_392_318, 8)), "cdebbcca")  # across a block end
        # Across 2^64: the C++ domain ends at position 2^64 - 1, Python continues.
        self.assertEqual(password(Puzzle("abcde", UINT64_MAX - 7, 40)), reference_substring("abcde", UINT64_MAX - 8, 40))

    def test_beyond_uint64_against_binary_search(self) -> None:
        generator = random.Random(1414)
        for _ in range(3000):
            seed = random_seed(generator)
            index = generator.randrange(2**64, 2**generator.randint(65, 2000))
            self.assertEqual(char_at(seed, index), seed[reference_chain(seed, index)[-1]])
        for index in (2**64, 10**50, 10**300, 2**4000 + 12345):
            self.assertEqual(substring("vnjqwtdb", index, 30), reference_substring("vnjqwtdb", index, 30))

    def test_block_boundaries_where_float_sqrt_fails(self) -> None:
        float_wrong = 0
        for n in (2**27 + 1, 2**40 + 7, 10**15 + 3, 2**64 + 1, 10**40 + 9, 2**500 + 1):
            for q in (triangle(n - 1) - 1, triangle(n - 1), triangle(n) - 1, triangle(n)):
                index = 5 + q
                expected_n, block_start = reference_block(5, index)
                self.assertEqual(source_index(5, index), 2 * expected_n - 2 - (index - block_start))
                float_n = (int(math.sqrt(8 * q + 1)) + 1) // 2 if q < 2**1000 else None
                float_wrong += float_n != expected_n
        self.assertGreater(float_wrong, 0)  # the exact isqrt is needed: floating point misplaces boundaries


class Part2Tests(unittest.TestCase):
    def test_offset(self) -> None:
        puzzle = Puzzle("abcde", 60, 8)
        self.assertEqual(part2(puzzle), password(Puzzle("abcde", 60 + 10**14, 8)))
        self.assertEqual(part1(puzzle), "dceacbed")  # Part 1 unchanged
        self.assertEqual(part2(Puzzle("ab", UINT64_MAX, 3)), reference_substring("ab", UINT64_MAX - 1 + PART2_OFFSET, 3))
        with self.assertRaises(ValueError):
            part2(Puzzle("abcde", 0, 1))  # the input start is validated before the offset
        with self.assertRaises(ValueError):
            part2(Puzzle("z", 1, 1))


class ParsingTests(unittest.TestCase):
    def test_accepted(self) -> None:
        expected = Puzzle("abcde", 60, 8)
        for text in ("Seed: abcde\r\nPassword start: 60\r\nPassword length: 8\r\n",
                     "Seed: abcde\nPassword start: 60\nPassword length: 8",
                     "\nSeed: abcde\n\nPassword start: 060\nPassword length: 8\n\n"):
            self.assertEqual(parse_puzzle(text), expected)
        huge = parse_puzzle("Seed: ab\nPassword start: 18446744073709551616\nPassword length: 1")
        self.assertEqual(huge.start, 2**64)  # no 64-bit limit

    def test_rejected(self) -> None:
        valid = ["Seed: abcde", "Password start: 60", "Password length: 8"]
        texts = ["", "\n", "\r\n", "Seed: abcde\nPassword start: 60", "\n".join(valid) + "\nx",
                 "\n".join(valid) + "\nSeed: x", "\n".join([valid[1], valid[0], valid[2]]),
                 "Seed: abcde\rPassword start: 60\nPassword length: 8"]
        for wrong_seed in ("Seed:abcde", "seed: abcde", "Seed: ", "Seed: ab cd", "Seed: ab\tcd", "Seed:  abcde",
                           "Seed: abcd\u00e9", "Seed: abc\ufffd"):
            texts.append("\n".join([wrong_seed, *valid[1:]]))
        for wrong_start in ("Password start:60", "Password start: +60", "Password start: -60", "Password start: 6x",
                            "Password start: ", "Password start: 60 ", "Password start: 1e3", "Password start: 1_000",
                            "Password start: \u0666\u0660", "Password start: \uff16\uff10"):
            texts.append("\n".join([valid[0], wrong_start, valid[2]]))
        texts.append("\n".join([*valid[:2], "Password length: 0x8"]))
        for text in texts:
            with self.subTest(text=text), self.assertRaises(ValueError):
                parse_puzzle(text)


@unittest.skipUnless(ACTUAL_INPUT.exists(), "personal input inputs/day08.txt not present")
class ActualInputTests(unittest.TestCase):
    def test_both_parts_against_references(self) -> None:
        puzzle = parse_puzzle(ACTUAL_INPUT.read_text())
        self.assertEqual(part1(puzzle), naive_substring(puzzle.seed, puzzle.start - 1, puzzle.length))
        self.assertEqual(part2(puzzle), reference_substring(puzzle.seed, puzzle.start - 1 + PART2_OFFSET, puzzle.length))


if __name__ == "__main__":
    unittest.main()
