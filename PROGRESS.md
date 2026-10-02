# Progress log

Autonomous run started 2026-10-02 while Jordan was at lunch. Newest status at the top
of "Status"; details below.

## Status

- **Built and verified:** rules engine, dense state index, value-iteration solver,
  independent Python verifier, Monte Carlo checks, `ur query`.
- **Solving:** full 7×7 solve running (`./build/ur solve 7 1e-13 8`, logs in
  `data/solve.log` and `data/solve_progress.log`). Pairs up to (3,6) were solved
  serially; I then added multithreaded sweeps (~4× faster), verified them against the
  serial results, and restarted the remaining pairs with 8 threads.

## What exists

| Command | What it does |
|---|---|
| `make test` | 21 tests: rules, differential vs naive engine, index bijection/round-trip on all 137,870,097 states |
| `./build/ur solve N [tol] [threads]` | solve all classes with x, y ≤ N; resumes from `data/values_X_Y.bin`; `UR_DATA=dir` to use another directory |
| `./build/ur check N` | max Bellman residual and value range over solved classes, V(start) per game size |
| `./build/ur sim N [games] [seed]` | Monte Carlo: self-play vs predicted V; optimal vs random/greedy |
| `./build/ur query MINE THEIRS MW TW` | all move values for every roll, e.g. `./build/ur query 1,6 5,9 2 2` |
| `./build/ur stats N` | best vs second-best gap histogram; greedy agreement rate |
| `./build/ur dump X Y` | every state of a class with its value (text) |
| `python3 tools/compare_values.py A B` | max difference between value files in two data directories |
| `python3 tools/verify_small.py` | independent re-implementation + policy iteration on (1,1) exact, (1,2), (2,1), (2,2) |

Note: a class (x, y) is exactly the set of positions of a game where the sides have x
and y pieces, so V(all pieces waiting in (k, k)) is the first-mover win probability
of a k-piece game.

## Verification so far

1. **Rules engine:** targeted tests per rule; differential test against an
   independent per-piece implementation over 20k random games (3.1M plies). Two
   injected bugs were both caught.
2. **Index:** brute-force bijection on all classes with x, y ≤ 4; round trip on every
   state of every class; class sizes match an independent combinatorial count.
3. **Solver vs independent solver** (`tools/verify_small.py`, separate rules code,
   policy iteration instead of value iteration):
   - (1,1) in exact fractions: max difference 4.1e-14, and every move the C++ values
     choose is exactly optimal.
   - (1,2), (2,1), (2,2) in float64: max difference 1.2e-13.
4. **Monte Carlo** (100k games each):
   - 3-piece: self-play 0.51508 vs V 0.51620 (z = −0.71); 200 random states: mean z² = 1.016.
   - 4-piece: self-play 0.51513 vs V 0.51616 (z = −0.65); 200 random states: mean z² = 1.037.
   - Mean z² ≈ 1 is what correct values predict; a biased solver would inflate it.
5. **Convergence error:** each sweep shrinks the change by a factor ρ ≈ 0.73–0.85
   (estimated from the progress log), so stopping at a change < 1e-13 leaves an
   estimated error of about delta·ρ/(1−ρ) ≈ 2–5e-13 per pair.
6. **Parallel vs serial solver:** re-solving every class ≤ 4 with 7 threads matches
   the serial values to within 1.7e-13 (consistent with item 5), at ~4× the speed.

## Solve results

V(start) = probability that the first player wins the k-piece game with optimal play:

| k | V(start) |
|---|---|
| 1 | 0.530049839525 |
| 2 | 0.518572907496 |
| 3 | 0.516201102238 |
| 4 | 0.516159233557 |

Decision analysis for classes x, y ≤ 4 (`ur stats 4`): 9,241,239 decisions with ≥ 2
legal moves. Smallest gap between the best and second-best move is in (1e-10, 1e-8] (3
decisions); no exact or near ties below 1e-10, so solver error (~1e-13) cannot flip any
choice. A capture > rosette > bear off > advance-furthest greedy rule picks a best move
in 70.6% of decisions.

Per-pair timings: `data/solve.log` (copied below when the run finishes).

## Decisions made on my own

- Doubles for values, convergence tolerance 1e-13 on the max per-sweep change.
- Initial values 0.5.
- Added multithreading mid-run because the projected serial time was ~1 h for the
  big pairs. The parallel sweep is asynchronous Gauss-Seidel (threads see each
  other's updates as they land), so results are reproducible only to ~1e-13, not
  bit-for-bit. Classes smaller than 200k states still sweep serially.
- Bugs/workarounds: the Makefile's test binary name clashed with its object
  directory (fixed); old linker output needs ad-hoc re-signing (Makefile does it).
- While the solve runs, development builds go to `build-dev/` (`make BUILD=build-dev`)
  so the running solver's binary is never overwritten.
