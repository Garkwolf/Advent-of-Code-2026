# Day 8: Word Pass (Python)

An alternative to the C++ solution in `src/day08.hpp`, with the same input format and output. It uses only the standard library and does not need the C++ build.

Intended minimum Python version: 3.10 (the tests use `X | None` annotations; the solution uses `str.removesuffix` from 3.9 and `math.isqrt` from 3.8). Only Python 3.13.2 has actually run the solution and the tests; for 3.10–3.12, both files were only checked to parse with the 3.10 grammar, which does not verify runtime compatibility.

## Run

From the repository root:

```powershell
python alternatives\python\day08\solution.py tests\day08_example.txt
python alternatives\python\day08\solution.py inputs\day08.txt
```

```text
Day 8 - Part 1: dceacbed
Day 8 - Part 2: edebcaac
```

## Test

```powershell
cd alternatives\python\day08
python -m unittest -v
```

The tests read `tests/day08_example.txt`. The actual-input test runs only when the git-ignored `inputs/day08.txt` is present.

## Puzzle

- **Extension:** step n (n = 1, 2, ...) copies the n characters at 1-based positions n .. 2n−1, reverses them and appends them.
- **Part 1:** the `Password length` characters from the 1-based `Password start`.
- **Part 2:** the same, with the start moved by 10^14.

## Algorithm

The program never builds the extended string. Each password character is found by mapping its position back to the seed.

The code uses 0-based indices. Let S be the seed length and T(m) = m(m+1)/2.
- **Block layout:** step n appends block n at indices S + T(n−1) .. S + T(n) − 1.
- **Which block:** index k ≥ S lies in block n exactly when T(n−1) ≤ q < T(n), where q = k − S. Since 8·T(m) + 1 = (2m+1)², this is the same as (2n−1)² ≤ 8q + 1 < (2n+1)². With the exact integer square root r = isqrt(8q + 1), that gives n = (r + 1) // 2.
- **Offset in the block:** j = q − T(n−1), with 0 ≤ j ≤ n − 1.
- **Source:** block n is the reverse of indices n−1 .. 2n−2, so its j-th character came from index 2n − 2 − j.

`char_at` applies `source_index` until the index falls inside the seed.

**Why it terminates.** The source index is at most 2n − 2. It is also below the block start S + T(n−1) whenever 2n − 1 ≤ S + T(n−1), which holds for every n once S ≥ 2. So each step moves to a strictly smaller index, and the loop ends in the seed. Because the source is O(√k), a lookup takes O(log log k) steps.

**Why the character is right.** Each step lands on the index the character was copied from, so the character never changes along the chain. The seed character at the end is therefore the requested one.

**One-character seeds.** Step 2 would need a third character, so a one-character seed only has indices 0 and 1. Anything beyond that is rejected.

## Contract

- **Input:** exactly three lines: `Seed: ` (printable ASCII without spaces), `Password start: ` and `Password length: ` (ASCII decimal digits; leading zeros allowed).
  - Blank lines and a trailing CR are ignored.
  - `int()` alone would also accept signs, underscores, spaces and non-ASCII digits, so the numbers are checked with `[0-9]+` first.
- **Requests:** `start ≥ 1` and `length ≥ 1`. A zero-length password is rejected, as in C++. The internal `substring` helper returns `""` for length 0.
- **Numbers:** the algorithm has no fixed-width limit; positions are arbitrary-precision `int`s, so there is no 64-bit cap. Separately, CPython 3.11 and later (and some earlier security releases) limit conversion between decimal text and `int` to 4300 digits by default. This limit applies only when the input numbers are parsed: a start or length with more than 4300 digits is rejected with an error. It can be raised with `sys.set_int_max_str_digits`, `PYTHONINTMAXSTRDIGITS` or `-X int_max_str_digits`. The output consists of characters, so it is not affected.

## Comparison with C++

| | C++ (`src/day08.hpp`) | Python |
|---|---|---|
| Finding the block | Binary search on a saturating L(N) = S + T(N), up to ~33 evaluations | One `math.isqrt` |
| Position range | uint64. Part 2 and the password end must fit in 64 bits | Unbounded |
| Explicit generation | `extend()`, kept in production as a cross-check | Only in the tests, as a reference |

## Complexity

- **Mapping steps:** for P password characters at positions up to K, the solver does O(P · log log K) mapping steps. Each step is a constant number of operations: one `isqrt` and a few multiplications.
- **Bit cost:** each operation works on b-bit integers, b ≈ log₂ K. While K stays within a few machine words (as it does for the puzzle), every operation is effectively constant time.
  - For very large K, the cost of one step is dominated by `isqrt` and multiplication, O(M(b)), where M is the cost of multiplying b-bit integers.
  - Each step roughly halves the bit length, so the costs form a geometric series. The first step dominates, giving O(P · M(log K)) bit operations in total.
- **Output memory:** O(P) for the password.
- **Working memory:** characters are looked up one at a time, so only one index chain is alive at once. The current index, `8q + 1`, its square root and the products each take O(log K) bits, so the extra memory is O(log K) bits, on top of the O(log K) bits for storing the start position itself.
- **Total memory:** O(P + log K). For puzzle-sized positions, the log K term is a few machine words.
