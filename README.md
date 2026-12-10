# Advent of Code 2026 (C++20)

One standalone executable per day (`day01`, `day02`, ...). Standard library only.

```
src/      dayNN.hpp (parsing + solving), dayNN.cpp (CLI entry point)
tests/    dayNN_test.cpp (unit tests), dayNN_example.txt (puzzle examples)
inputs/   dayNN.txt — personal puzzle inputs (git-ignored)
```

## Days

All days are C++20. N = input size, D = number of distinct IDs; V / E = graph vertices / edges; for grids, W × H cells, M = min(W, H).

| Day | Title | Algorithm | Time | Space |
|---|---|---|---|---|
| 01 | Dusty Shed | Hash-map frequency count; partial sort of the first 4 entries (most / least frequent) with a 3rd-vs-4th tie check; overflow-checked product | O(N + D) expected | O(D) |
| 02 | Fulminating Farmland | Part 1: per instruction, add `((target - current - 1) mod 6) + 1` (no waypoint simulation). Part 2: the furthest-first order is all reds, then v, b, g, y, o grouped; every step but one passes red again, so the distance is `6N - (6 - m)`, where m is the smallest non-red color index present (6 if none) | O(N) | O(1) auxiliary |
| 03 | Foggy Forest | Part 1: each pair of trees in a row (side d apart) is the top edge of a candidate square; check the two trees d rows below. Part 2: each pair of trees P, Q with canonical side vector v = Q − P (dx > 0, dy ≥ 0) generates the corners P + rot(v), Q + rot(v), rot(a, b) = (−b, a); exactly one side of every square is canonical, so each square is counted once | Part 1: O(W·H + T·M), T = trees; Part 2: O(W·H + T²) | Part 1: O(1) auxiliary; Part 2: O(T) |
| 04 | Perilous Pier | Minimum period with wildcards: for p = 1, 2, …, accept the first period where every residue class mod p has at most one distinct known color (`?` matches anything); p = length always works. Part 1 applies it to each line, Part 2 to all lines concatenated (same solver; rejected periods usually fail after a few known colors) | O(n·p\*) ≤ O(n²) worst case, n = barcode length, p\* = answer | Solver: O(1) auxiliary, no allocation; parsed document: O(n) |
| 05 | Rhythmic Factory | One breadth-first search over displayed values from 0 serves both parts: a value's future depends only on the value, so its first (shallowest) visit dominates and every value is expanded once. Part 1: at most 3 presses, hash-set visited set (values are unbounded). Part 2: unlimited presses until no new value appears, display 0..9999, a press whose result would exceed 9999 is a no-op (self-loop); visited set is a `std::bitset<10000>`. Buttons are an enum + operands; digit operations (append, replace, octal, backspace) are integer-only and take an upper limit, rejecting results beyond it before any multiply/add can overflow | Part 1: O(R·B·L), R = distinct values reached with < 3 presses (≤ 1 + B + B²); Part 2: O(R·B·L), R ≤ V + 1 = 10 000 reachable values; B = buttons, L ≤ 22 digits per operation | Part 1: O(R′), R′ = reachable values; Part 2: O(R) queue + O(V) bits |
| 06 | Obscured Airfield | Part 1: multi-source BFS from all boundary lights (degree < 4) gives each light its distance to the nearest boundary, which in an n × n grid is min(r, c, n−1−r, n−1−c); for odd n that is maximal, (n−1)/2, only at the geometric center. Part 2: BFS from a corner O and an adjacent corner A gives d_O = r + c and d_A = r + (n−1−c), so r = (d_O + d_A − (n−1))/2 and c = (d_O − d_A + (n−1))/2 for just the anchors and the target; then each of the 8 square symmetries (axis swap + two signs) gets its translation from the first anchor and must match every other anchor; the answer must be the same under every matching placement (otherwise ambiguous). Arbitrary IDs are mapped to compact indices with a hash map; adjacency is a fixed `std::array` of 4 neighbors per light; duplicate edge declarations are ignored. Cheap checks reject non-square / inconsistent graphs | O(V + E) expected | O(V + E) graph; Part 2: O(V) auxiliary |
| 07 | Lava Flows | Every instruction is kept (a location may have several definitions; names may only be referenced). Part 1: from the target, a DFS collects its dependency closure; inside it, event-driven forward propagation fires an instruction once all its dependencies are known (absolute ones first, each instruction at most once); the first instruction to fire determines a location and every later one must agree (conflict → error); undefined names, anchorless cycles and anything outside the closure are irrelevant; coordinates are exact dyadic rationals (numerator / 2^k, overflow-checked 64-bit). Part 2: every instruction is a linear equation (A = p, B − A = d, 2C − A − B = 0) with one coefficient row and two right-hand sides (x, y); a BFS restricts the system to the target's connected component and orders its columns farthest-first with the target last; rows are reduced one at a time to echelon form by sparse integer-only elimination (row·b/g − pivot·a/g, g = gcd, then the whole row is divided by its gcd); a row cancelling to 0 = c ≠ 0 is a contradiction; the target is unique exactly when its column becomes a pivot, whose row then reads a·target = (x, y), so free variables never get arbitrary values; the answer is a reduced fraction. All arithmetic is overflow-checked int64 (sign-magnitude products, exact whenever the result fits) | Part 1: O(I + L) expected, I = instructions, L = locations. Part 2: O(I + L) for the component search plus elimination: worst case O(E·V²) for E equations, V variables (fill-in can make rows dense); on the actual input rows stay ≤ 6 terms | Part 1: O(I + L). Part 2: O(I + L + stored row terms), worst case O(V²) |
| 08 | Word Pass | Step n appends the reverse of the n characters at 1-based positions n..2n−1, so the length after N steps is L(N) = S + T(N), T(N) = N(N+1)/2 (S = seed length). Both parts use random access instead of building the string: position K > S lies in block N, the fewest steps with L(N) ≥ K (binary search over the saturating, overflow-free L), at offset R = K − L(N−1), and was copied from K′ = 2N − R ≤ L(N−1) < K; repeat until K ≤ S. K′ = O(√K), so a lookup needs O(log log K) mappings (5–7 per character at 10^14). Part 2 adds 10^14 to the start (overflow-checked). The whole uint64 position range is supported; a 1-character seed has only 2 positions. Explicit generation (`extend`) is kept as a cross-check, and both examples are verified at compile time (`constexpr std::string`) | O(P · M · log N) for P password characters, M = O(log log K) mappings, N ≈ √(2K) | O(P) for the password |
| 09 | Peaceful Parlor | Every non-obstruction tile is a vertex and every pair of adjacent non-obstruction tiles shares one edge (unknown / connected / disconnected), stored once, so connections are reciprocal by construction; boundary edges and edges into obstructions do not exist. Original traces fix their four edges (a trace leading off the board or into an obstruction, or two traces disagreeing, is a contradiction). A FIFO work queue then settles tiles using their connected (c) and unknown (u) direction masks: c = 2 disconnects the remaining unknown edges, c + u = 2 connects them, and c > 2 or c + u < 2 is a contradiction; each changed edge queues the neighbor. Both rules hold in every complete board, so nothing is guessed; edges only go from unknown to decided, so it terminates, and the monotone rules give the same fixed point in any order. Tiles with two known connections become traces; the print time sums cost × (1 + r + 1000c) with overflow-checked uint64. Part 1 deliberately ignores the single-loop requirement. Part 2 (one closed circuit through every open tile) reuses the parser, network, local rules and scoring, and alternates them with a separate premature-cycle rule: each round rebuilds the components of the connected edges in a disjoint-set forest over the open tiles only (union by size, path compression, sizes count trace tiles); connected edges closing a cycle that misses a tile are a contradiction, and every unknown edge inside a component smaller than all open tiles is disconnected (closing the final circuit stays allowed); then local propagation resumes. A cycle can never be extended, so both deductions are sound. Rounds end when nothing is forbidden. If every edge is decided the circuit is the only one, and it is certified by an independent traversal of the board (shapes, reciprocity, boundary, obstructions, every trace visited once), which also re-sums the print time; otherwise the board is reported as unresolved (or impossible if the remaining edges cannot join all tiles), never guessed. This is not a general Hamiltonian-cycle solver. On the actual input it completes in 7 rounds; an incremental variant (path endpoints tracked in the forest) was ≈ 3 ms faster but couples the rule to the local solver | Part 1: O(V + E) = O(W·H), at most E edge transitions and V + E queue visits. Part 2: O(R · (V + E) · α(V)) for R rounds; each non-final round forbids at least one edge, so R ≤ E + 1 in the worst case (R = 7 on the actual input) | O(W·H): per tile 1 tile byte, 2 edge-state bytes and 3 vertex bytes (two masks, a queued flag); the queue holds at most V + E entries; Part 2 adds a forest (2 words per open tile) and a tile-to-vertex index |
| 10 | Icy Expanse | Regions are separated by blank lines and parsed separately (rows of a region must have equal length). Every walkable tile (`.`, `@`, `S`) is a vertex; a breadth-first search from each not-yet-reached walkable tile numbers the vertices of one connected component contiguously (the vertex array doubles as the queue) and records its size, robots and shelters; each vertex stores its four directional transitions, a blocked move (crystal or region edge) being a self-loop. Supported domain, validated and otherwise rejected: every robot's component contains no other robot and exactly one shelter (robot-free components may contain anything; a region needs a robot), so robots never meet and each robot's shelter is forced. Part 1 (one robot moves per instruction): the minimum is the sum of independent shortest-path distances (each robot needs at least its distance; moving robots one after another achieves it), from one multi-source BFS from all shelters. A robot without a reachable shelter is unsolvable; shared components (multi-agent search) and several shelters per robot (an assignment choice) are unsupported, never guessed. Part 2 (every instruction moves all robots; blocked robots stay, shelters are not absorbing): a region state is the tuple of local robot positions, encoded mixed-radix in a uint64 (product of component sizes checked to fit; 17^12 needs 50 bits). One robot: its Part 1 distance. Otherwise, for every pair of robots a dense pattern database holds the exact distance from every pair state to the pair's goal, by reverse BFS from the joint goal; reverse edges come from explicit per-direction predecessor lists (moves are not invertible by the opposite direction), taking for each common direction the Cartesian product of both robots' predecessor lists, self-loops included. Two robots: the database's start distance is the answer. Three or more: A* with h = max over pairs (each pair is a projection, hence a relaxation, of the full problem, so h is admissible and consistent, and an unreachable pair proves the state dead; the pairs overlap, so their sum is not admissible), a sparse hash map of best g scores and parents, a priority queue ordered by f then larger g, stale entries skipped, improvements re-queued, termination when the goal is removed (empty queue = unreachable). An optimal command sequence is reconstructed (parents, or descent along the exact table). Measured on the actual input: 146–1 590 expanded states per A* region versus 0.3–4.5 M for plain BFS (region 2, 17^12 states, was aborted after 90 M); triple databases expand fewer states but cost 7–120 ms to build versus ≈ 1 ms for pairs. The example is verified at compile time for Part 1 | Part 1: O(W·H) per region. Part 2: pair databases O(Σ n_i·n_j) for components of n_i tiles (each pair state is labelled once; every reverse edge is enumerated once); A* is exponential in the number of robots in the worst case (up to Π n_i states), not polynomial; for k robots and P queue insertions it takes O(P·(k² + log P)) expected time, since each expansion decodes a state in O(k) and each of its ≤ 4 successors needs an O(k) encoding, k(k−1)/2 table lookups for h, a hash-map lookup and a heap push | Part 1: O(W·H): per vertex 4 transitions, its tile index and a distance (24 bytes). Part 2: predecessor lists (4 per tile, CSR), 4 bytes per pair-database entry (Σ n_i·n_j, capped at 2^28 entries per pair), and per reached state a hash-map node (key, g, parent, command) plus queue entries; no dense storage over the full state space |

## Build

Requires CMake ≥ 3.20 and a C++20 compiler (tested with MSVC / Visual Studio 2026).

```powershell
cmake -S . -B build
cmake --build build --config Release
```

## Run

Each executable takes the input file path as its only argument:

```powershell
.\build\Release\day01.exe tests\day01_example.txt
.\build\Release\day01.exe inputs\day01.txt
.\build\Release\day02.exe tests\day02_example.txt
.\build\Release\day02.exe inputs\day02.txt
.\build\Release\day03.exe tests\day03_example.txt
.\build\Release\day03.exe inputs\day03.txt
.\build\Release\day04.exe tests\day04_example.txt
.\build\Release\day04.exe inputs\day04.txt
.\build\Release\day05.exe tests\day05_example.txt
.\build\Release\day05.exe inputs\day05.txt
.\build\Release\day06.exe tests\day06_example.txt 7 1:11,20 2:10,22 3:12,20
.\build\Release\day06.exe inputs\day06.txt
.\build\Release\day07.exe tests\day07_example.txt SHOVEL SHOVEL
.\build\Release\day07.exe tests\day07_example2.txt M A
.\build\Release\day07.exe inputs\day07.txt
.\build\Release\day08.exe tests\day08_example.txt
.\build\Release\day08.exe inputs\day08.txt
.\build\Release\day09.exe tests\day09_example.txt
.\build\Release\day09.exe inputs\day09.txt
.\build\Release\day10.exe tests\day10_example.txt
.\build\Release\day10.exe inputs\day10.txt
```

(With single-config generators such as Ninja, the executable is at `build/day01`.)

Day 6 Part 2 takes optional `<target-id> <id>:<x>,<y> ...` arguments (target light, then anchors); without them it uses the actual puzzle's anchors and target.

Day 7 takes optional `<part-1-target> <part-2-target>` location names; without them it uses SHOVEL and X.

## Test

```powershell
ctest --test-dir build -C Release --output-on-failure
```

## Adding a day

1. Add `src/dayNN.hpp`, `src/dayNN.cpp`, `tests/dayNN_test.cpp`, `tests/dayNN_example.txt`.
2. Copy the Day 01 block in `CMakeLists.txt` and rename.
3. Put your input in `inputs/dayNN.txt`.
