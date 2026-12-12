# Day 11: Sprawling Warehouse (C#)

An alternative to the C++ solution in `src/day11.hpp`, with the same input format and output. Every number is a `System.Numerics.BigInteger` (arbitrary precision, limited only by the implementation and by available memory and time), so no program is rejected because a value leaves 64 bits. It uses only the .NET base class library: no NuGet packages and no test framework.

## Environment

| | |
|---|---|
| Required SDK | .NET 10 SDK (any 10.0.x) |
| Target framework | `net10.0` |
| C# language version | 14 (set explicitly in both `.csproj` files) |
| Verified with | SDK 10.0.405 and runtime Microsoft.NETCore.App 10.0.16 on Windows 11 |

Both projects enable nullable reference types, treat warnings as errors and use `InvariantGlobalization`. Numbers are also parsed and printed with `CultureInfo.InvariantCulture`.

## Build, run and test

From the repository root:

```powershell
dotnet build alternatives\csharp\day11\Day11.Tests -c Release          # builds both projects
dotnet run --project alternatives\csharp\day11\Day11 -c Release -- tests\day11_example.txt
dotnet run --project alternatives\csharp\day11\Day11 -c Release -- inputs\day11.txt
dotnet run --project alternatives\csharp\day11\Day11.Tests -c Release
```

```text
Day 11 - Part 1: 3545
Day 11 - Part 2: 40
```

**Solver exit codes:** 0 on success. 1 for a usage error, an unreadable file or malformed input; the message (`Error: line N: ...`) goes to standard error.

**Test runner:** it runs 12 test groups and prints one `ok` or `FAIL` line per group, with each failed check's line number and expression on standard error. A check is a single assertion, and many checks run in loops over generated cases: 820,887 with the personal input, 32,094 without it. The last line is `All N checks passed` or `F of N checks failed`.
- **Exit codes:** 0 when every check passes, 1 otherwise (including an unexpected exception).
- **Fixtures:** it reads the committed `tests/day11_example.txt`.
- **Personal input:** the actual-input group prints `skipped` when `inputs/day11.txt` is absent.
- **No other builds needed:** it needs neither the C++ nor the Python build.

## Layout

- **`Day11/Solver.cs`:** parsing, forward execution and reverse interval execution, as public static methods the tests call directly.
- **`Day11/Program.cs`:** the command-line entry point.
- **`Day11.Tests/Program.cs`:** a console test runner (`Check` uses `CallerArgumentExpression`). It includes independent references that share no code with the solver.

## Input grammar

The grammar is the same as in C++:

```text
instruction := "acc = " ("acc + " number | number " - acc") [" if acc " ("<" | ">") " " number]
number      := ["-"] digits, canonical: no "+", no redundant leading zero, no "-0"
```

- **Line endings:** lines are separated by LF; one CR before the LF (or at the end of the input) is dropped, so LF, CRLF and a missing final newline all work.
- **Rejected input:** empty lines and empty input.
- **Number syntax:** each number token is checked first (`-` followed by `0`–`9` only). Only then does `BigInteger.Parse` run, so its extra syntax (spaces, `+`, Unicode digits, separators) is never accepted.
- **Encoding:** the file is decoded as Latin-1, one char per byte, so the parser sees the same bytes as the C++ version. A BOM or any non-ASCII byte is rejected by the grammar.
- **One deliberate difference:** numbers have no fixed-width range limit, only practical memory and time limits. C++ rejects anything outside int64.

## Algorithm

**Part 1** runs the program from 2026.
- Each condition is a strict comparison on the incoming accumulator.
- A false condition leaves the accumulator unchanged without any arithmetic.

**Part 2** runs the program backwards on a normalized interval list: sorted, inclusive, disjoint and non-adjacent `Interval(First, Last)` values. It starts from `[2026, 2026]`. For each instruction, from last to first:
- **Inverse:** `acc + X` maps an output interval `[a, b]` to `[a − X, b − X]`, keeping the order. `X − acc` maps it to `[X − b, X − a]`, reversing the order, so the output list is read backwards.
- **Executed branch:** the inverse image clipped to the condition's true domain. For `acc < Y` that is p ≤ Y − 1; for `acc > Y` it is p ≥ Y + 1.
- **Skipped branch** (conditional instructions only): the output set itself, clipped to the false domain. For `acc < Y` that is p ≥ Y; for `acc > Y` it is p ≤ Y.
- **Combining:** empty intervals are dropped, and one linear merge combines the two sorted branches, coalescing overlapping and adjacent intervals.

The count is Σ (Last − First + 1), summed in `BigInteger`. The integers themselves are never enumerated.

## Correctness

- **The inverses are exact.** p ↦ p + X and p ↦ X − p are bijections of the integers, so the predecessors of an interval are exactly the interval mapped back.
- **The branches cover every predecessor.** A predecessor p either satisfies the condition, so its output is op(p) (executed branch), or it does not, so its output is p (skipped branch). The two cases are disjoint and together cover all p.
  - The condition is tested on p because forward execution tests the incoming value. Testing the output value would describe a different program.
- **The lists stay normalized.** Translation keeps the order, reflection reverses it, and clipping to a half-line only shortens or drops intervals. Each map is a bijection, so gaps are kept and each branch is already sorted and normalized. Coalescing only joins intervals that overlap or touch (`next.First ≤ last.Last + 1`), so the represented set is unchanged.
- **The linear merge is valid.** Each branch is sorted, so taking the smaller `First` each time yields all intervals in ascending order, which is all the coalescing step needs.
- **Completeness by induction.** After reversing instructions k..n−1, the list holds exactly the accumulators before instruction k from which the rest of the program ends at the target. The base case is {target}; each step is the exact preimage. After all instructions, it holds exactly the valid initial values.
- **No double counting.** The intervals are disjoint, so every integer of the set is counted exactly once. `CountValues` checks this and rejects a list that is not normalized.

## Arbitrary precision compared with C++

C++ keeps every value in int64. It rejects a program as soon as a result, or an intermediate reverse set, needs a value outside that range, even when an earlier instruction would have removed it again. It also cannot count 2^64 or more solutions. C# computes all of these exactly. The tests include:

| Program | Target | C# result | C++ |
|---|---|---|---|
| `acc = acc + 1 if acc < -9223372036854775808` | −2^63 | {−2^63 − 1, −2^63}, count 2 | rejected |
| `acc = acc + -1 if acc > 9223372036854775807` | 2^63 − 1 | {2^63 − 1, 2^63}, count 2 | rejected |
| `acc = 0 - acc if acc < 0` / `acc = acc + 1` | −2^63 | empty, count 0 | rejected (intermediate −2^63 − 1) |
| n × `acc = acc + -2^k if acc > 2^k - 1` (k = n−1..0), then `acc = acc + 2026` | 2026 | [0, 2^n − 1], count 2^n (tested for n up to 300) | out of range for n ≥ 64 |

The last row works because the conditional subtractions remove the binary digits of every x in [0, 2^n), which maps that range exactly to 0. Negative values are unchanged, and any x ≥ 2^n loses at most 2^n − 1, so it never reaches 0.

The tests also cover:
- forward runs that leave 64 bits and come back;
- operands and thresholds with hundreds of digits;
- initial values of ±2^1000;
- reflection and merging near 3^400.

## Complexity

Let K_i be the number of intervals after reversing instruction i.
- **Interval operations:** Part 2 does O(Σ K_i) of them (inverse, clip, merge). There is no sort, unlike the reference used in the tests.
- **Cost per operation:** each one is a constant number of `BigInteger` additions, subtractions and comparisons, which cost O(b) for b-bit endpoints. b ≈ |log₂ of the largest endpoint|; on the actual input, endpoints have at most 47 bits.
- **Total Part 2 time:** O(Σ K_i · b), plus allocation: most `BigInteger` results allocate a new value.
- **Interval growth:** K_i can grow exponentially with the number of conditional instructions (at most doubling per instruction), so the method is not polynomial in the program length.
- **Represented values vs stored intervals:** the number of values represented (the answer) is unrelated to K_i. A single interval can hold 2^300 values.
- **Memory:** O(max K_i · b) bits. Endpoints that do not fit in 32 bits each carry a small heap-allocated `uint[]`, so the per-interval overhead is larger than C++'s 16 bytes.
- **Part 1:** O(n) additions and comparisons on the accumulator's bit length.

## Measured performance

On the actual input (163 instructions, Release build, .NET 10.0.16, minimum of 30 in-process runs after 10 warm-up runs):
- **Time:** parsing 0.08 ms, Part 1 0.01 ms, Part 2 142 ms. A whole process run takes about 0.34 s, including runtime start-up and JIT compilation.
- **Memory:** three metrics, each measuring something different.
  - Cumulative allocation of one Part 2 run: 84 MiB, mostly short-lived `BigInteger` values.
  - Memory retained by the final interval list: 14.4 MiB.
  - Peak working set of the whole benchmark process: 105 MiB.
- **Cost of BigInteger:** for comparison only, a scratch copy of the solver using `long` instead ran Part 2 in 5.6 ms. That copy is not part of the repository, and it has neither the C++ overflow checks nor the BigInteger range guarantees; it gives the right answer only because this input stays far inside 64 bits.
- **C++ for reference:** the C++ solution takes 11 ms for Part 2 in the same kind of measurement.
