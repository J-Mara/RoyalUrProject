# Royal Game of Ur — Optimal Strategy

## Goal

Compute the optimal policy for the Royal Game of Ur under the Finkel rules below:
for every reachable game state and every dice roll, the move that maximizes the
probability of the player to move winning the game.

## Ground rules for Claude

- **External results:** the solution was built from first principles without consulting
  published solutions. On 2026-10-14 the author asked to check it against the literature, so
  published results (e.g. RoyalUr.net's solved Finkel game) may now be consulted to
  *verify* our work; see "External verification" in docs/lab-notebook.md.
- General CS/algorithms knowledge (dynamic programming, value iteration, retrograde
  analysis, state encoding, etc.) is fair game.
- The user wants to practice delegation to an agent: Claude may propose approaches
  and drive implementation end-to-end. Check in on design decisions that are hard to
  reverse (state encoding, solver algorithm, on-disk formats) before building on them.
- The user has an MS in CS and is fluent in many languages — no need to explain basics.

## Rules (Finkel ruleset) — the source of truth

The rules engine must implement exactly this. If any case is ambiguous, ask; don't guess.

- **Players and pieces:** 2 players, 7 pieces each. All start off-board.
- **Dice:** 4 binary (tetrahedral) dice; roll = number of marked tips, 0–4, with
  probabilities 1/16, 4/16, 6/16, 4/16, 1/16.
- **Path:** each player's piece travels 14 squares, then exits:
  - squares 1–4: the player's private lane
  - squares 5–12: the shared middle row (pieces of both players can meet here)
  - squares 13–14: the player's private lane
  - exiting is "square 15"
- **Rosettes:** path squares 4, 8, and 14. Square 8 is the shared central rosette.
- **Moving:** move one piece exactly `roll` squares forward. Entering a new piece
  counts as moving from square 0 (so a roll of 1 puts it on square 1).
- **Blocked moves:** a piece cannot land on a square occupied by its own piece, and
  cannot land on an opponent's piece on a rosette (rosettes are safe).
- **Capture:** landing on an opponent's piece on a non-rosette shared square sends
  that piece back off-board. Capturing does not grant an extra turn.
- **Exiting:** requires the exact roll (a piece on square 14 needs a 1, square 13 needs a 2, etc.).
- **Extra turn:** landing on a rosette grants another roll. Exiting does not.
- **Forced moves:** if any legal move exists, the player must make one. On a roll of 0,
  or if no legal move exists, the turn passes.
- **Winning:** the first player to move all 7 pieces off the board wins.

## Tech

- C++17 (the installed Apple clang 12 only partially supports C++20), built with plain `make`.
- Machine: Apple M2, 8 cores, **8 GB RAM**. Keep memory in mind for any table over all states.
- Layout: `src/` (engine + solver), `tests/` (unit tests), `tools/` (scripts), `data/`
  (generated outputs, gitignored).
- Commands:
  - `make` builds everything
  - `make test` builds and runs the tests
  - `make clean`

## Code map

- `src/ur.h`, `src/ur.cpp`: rules engine. `State` is always from the perspective of
  the player to move (side 0); `apply` returns the next position from the next mover's
  perspective (flipped unless an extra turn was earned).
- `src/index.h`, `src/index.cpp`: dense per-class state numbering (see header comment).
- `src/solver.h`, `src/solver.cpp`: value iteration per class pair; value files
  `data/values_X_Y.bin` (32-byte header, then doubles in index order).
- `src/certify.h`, `src/certify.cpp`: interval-iteration certification; certified policy
  files `data/policy_X_Y.bin` (format in the header comment).
- `src/sim.h`, `src/sim.cpp`: Monte Carlo play with optimal/random/greedy policies.
- `src/main.cpp`: the `ur` CLI (solve, check, sim, query, stats, calibrate, serve, dump; run `./build/ur` for usage).
- `src/server.h`, `src/server.cpp`: local HTTP server for the practice UI; `/api/analyze` JSON
  (includes rule-card scores from `heuristics/card.model` when present).
- `web/`: practice UI (plain HTML/CSS/JS, no build step). All rules/values come from the
  server; the JS only draws, rolls dice and keeps score.
- `src/features.h`, `src/heuristics.h` (+ .cpp): move features, `ur dataset`, `ur heval`
  (heuristic model files). `tools/heuristics.py`, `fit_terms.py`, `ladder.py`, `card.py`:
  heuristic analysis; results in `heuristics/README.md`.
- `src/rgu.h`, `src/rgu.cpp`: `ur import-rgu`, RoyalUr.net lookup-table import (cross-check only).
- `tools/fetch_tables.sh`: download the solved tables from the GitHub release;
  `docs/DATA.md` documents the table formats.
- `tools/verify_small.py`: independent Python rules + policy iteration on small classes.
- `tools/compare_values.py`: max difference between value files in two data dirs.
- `docs/RESULTS.md`: the write-up; `docs/lab-notebook.md`: chronological log of results
  and decisions (append new work there).
- `tests/test_rules.cpp`: targeted tests per rule.
- `tests/test_index.cpp`, `tests/test_solver.cpp`, `tests/test_certify.cpp`: index
  bijection; solver regression; certifier brackets verified values on small classes.
- `tests/test_reference.cpp`: differential test against an independent naive
  implementation over 20k random games. Keep it passing on any engine change.

## Working conventions

- Rules-engine correctness comes first: everything downstream depends on it. Every
  rule above needs tests, including edge cases (blocked rosette, exact exit, no-move pass).
- Commit at meaningful checkpoints with clear messages.
- Large generated files (solved tables, etc.) go in `data/` and are not committed.
- While a long `./build/ur` job is running, build with `make BUILD=build-dev` so the
  running binary isn't overwritten.
