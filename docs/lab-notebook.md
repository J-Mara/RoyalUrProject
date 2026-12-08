# Lab notebook

The chronological development log, kept while the project was built (October 2026). It
records results, checks and decisions as they happened, including dead ends. For the
polished write-up see [RESULTS.md](RESULTS.md).

## Status

- **The full 7×7 game is solved.** All 49 classes, 137,870,097 states, values in
  `data/values_X_Y.bin` (1.0 GB, not committed). First-player win probability of the
  standard 7-piece game with optimal play: **0.515404732508**.
- Wall time: ~2.5 min serial for pairs up to (3,6), then ~11 min with 8 threads for the
  rest (per-pair table below).
- All full-game checks pass (residual, independent re-solve at a 50× tighter
  tolerance, 1M-game simulation, near-tie analysis); see "Full-game checks".
- Autonomous run finished: the stopping condition "full 7×7 solved" was reached.
- **The optimal policy is certified** (interval iteration, see "Certification"): every
  one of the 526,203,867 decisions has a provably unique best move, stored in
  `data/policy_X_Y.bin` (263 MB). V*(start, 7 pieces) = 0.515404732508 ± 2.5e-12.

## What exists

| Command | What it does |
|---|---|
| `make test` | 25 tests: rules, differential vs naive engine, index bijection/round-trip on all 137,870,097 states, solver regression |
| `./build/ur solve N [tol] [threads]` | solve all classes with x, y ≤ N; resumes from `data/values_X_Y.bin`; `UR_DATA=dir` to use another directory |
| `./build/ur check N` | max Bellman residual and value range over solved classes, V(start) per game size |
| `./build/ur sim N [games] [seed]` | Monte Carlo: self-play vs predicted V; optimal vs random/greedy |
| `./build/ur query MINE THEIRS MW TW` | all move values for every roll, e.g. `./build/ur query 1,6 5,9 2 2` |
| `./build/ur stats N` | best vs second-best gap histogram; greedy agreement rate |
| `./build/ur certify [threads]` | interval iteration: certify every decision, write policy files, bound the value error |
| `./build/ur policycheck` | policy files vs value-iteration argmax for every state and roll |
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

V(start) = probability that the first player wins the k-piece game with optimal play
(class (k, k) with every piece waiting):

| k | V(start) |
|---|---|
| 1 | 0.530049839525 |
| 2 | 0.518572907496 |
| 3 | 0.516201102238 |
| 4 | 0.516159233557 |
| 5 | 0.516026115570 |
| 6 | 0.515731684032 |
| **7** | **0.515404732508** |

Per-pair solve (tolerance 1e-13; pairs from (4,5) on used 8 threads):

| pair | states | sweeps | seconds |
|---|---|---|---|
| (3,6) serial | 3,136,128 | 180 | 80.0 |
| (4,5) | 4,841,370 | 151 | 21.9 |
| (3,7) | 4,375,872 | 200 | 25.9 |
| (4,6) | 7,866,840 | 168 | 40.0 |
| (5,5) | 4,764,795 | 146 | 21.1 |
| (4,7) | 10,662,504 | 181 | 58.7 |
| (5,6) | 14,999,784 | 160 | 74.3 |
| (5,7) | 19,794,744 | 174 | 109.4 |
| (6,6) | 11,475,388 | 161 | 59.2 |
| (6,7) | 29,598,456 | 168 | 163.5 |
| (7,7) | 18,746,644 | 170 | 106.2 |

(Smaller pairs: `data/solve.log`.)

### Full-game checks

- `ur check 7`: max Bellman residual over all 137.9M states **8.1e-14**; all values
  in [0.000026, 0.999981].
- `ur sim 7 200000`: self-play from the start 0.51433 vs V 0.51540 (z = −0.96);
  200 random states × 1000 games: mean z² = 1.011, max |z| = 2.61.
- Optimal vs random: optimal wins 99.9% (either seat). Optimal vs greedy: 96.5% as
  first player, 95.7% as second. (Greedy almost never enters new pieces voluntarily,
  so it is a weak baseline.)
- `ur stats 7`: 526,203,867 decisions with ≥ 2 legal moves (plus 23.5M forced moves).
  Gap between best and second-best move: 68.1% > 1e-2, 31.5% in (1e-4, 1e-2],
  0.40% in (1e-6, 1e-4], 22,186 in (1e-8, 1e-6], 226 in (1e-10, 1e-8], **2** in
  (1e-12, 1e-10], none below. Greedy picks a best move in 59.1% of decisions.
- The 2 near ties (gap 5.1e-11 and 4.0e-11):
  - `ur query 1,2,6,7,11,12 2,3,9,13 0 0`, roll 4: 1→5 vs bearing off from 11
  - `ur query 1,2,3,4,7,12,13 13 0 0`, roll 2: 4→6 vs 12→14 (rosette)
  Re-solving at tolerance 2e-15 gives the same gaps (5.10e-11, 4.02e-11) and the
  same best moves (bear off from 11; 4→6), so these are real differences, ~100× the
  solution error. **Every decision in the game has a unique best move.**
- **Tight re-solve** (all classes, tolerance 2e-15, 168–200 sweeps per big pair, ~12
  min): max difference from the main 1e-13 solution over all 137.9M values is
  **5.1e-13**, matching the predicted error. V(start, 7 pieces) = 0.515404732509 at
  the tighter tolerance.
- `ur sim 7 1000000 42`: self-play 0.51516 vs V 0.51540 (z = −0.50); 200 random
  states × 5000 games: mean z² = 1.074. Earlier runs all had slightly negative
  self-play z; pooled over 1.2M games z ≈ −0.84, so no evidence of bias.
- `make test` now also re-solves classes ≤ 2 (serial and threaded) and checks values
  against the independently verified ones.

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

## Certification

Goal: prove (assuming the engine has no bugs) that the stored best move is *the*
optimal move for every state and roll, not just optimal up to numerical error.

**Why V\* is well defined.** The game ends with probability 1 under *any* strategies:
from any state, suppose the opponent rolls 0 and the mover rolls something with a legal
move. Such a roll always exists: if the lead piece is on 11+ the exact exit roll works;
otherwise at most one of rolls 1–4 is blocked (only by an opponent on the central
rosette); with no pieces on the board, entering is always legal. Each move adds ≥ 1 pip
of progress (≤ 7·15 total) and nothing captures the mover, so the game ends within 210
turns with probability ≥ (1/16)^210 from every state, whatever is chosen. So this is a
stopping game: V\* exists, is the unique fixed point of the Bellman equation, and
choosing the move with the highest V\*-value is optimal.

**Method** (`src/certify.h`, `ur certify`): keep lo(s) ≤ V\*(s) ≤ hi(s), start at
[0, 1], and apply the Bellman update to the bounds (extra turn: [lo, hi] of the
successor; opponent's turn: [1 − hi, 1 − lo]; bearing off the last piece: [1, 1]).
The update is monotone, so valid bounds stay valid regardless of sweep order or
parallel reads. Each new bound gets 1e-14 of slack against rounding (an update is ~10
IEEE operations on numbers ≤ 16, total error < 1e-15). A decision is certified when the
best move's lower bound exceeds every other move's upper bound.

**Result** (`data/certify.log`, ~25 min with 8 threads):

| | |
|---|---|
| decisions certified | **526,203,867 / 526,203,867** |
| smallest margin (best.lo − max other.hi) | 4.005e-11 (the (7,1) near tie) |
| largest bound gap hi − lo | 4.24e-12 |
| proven error of the value-iteration solution | ≤ 2.42e-12 everywhere; never outside the bounds |
| `ur policycheck` | 551,480,388 (state, roll) entries; policy files = value-iteration argmax everywhere |

So the earlier (heuristic) error estimate of ~5e-13 per pair was in the right range;
the rigorous bound across chained pairs is ≤ 2.4e-12.

**Policy file format:** `data/policy_X_Y.bin`, 32-byte header (`URP1`, version, x, y,
count), then one `uint16` per state in index order; bits 4(r−1)…4(r−1)+3 hold the
from-square (0 = enter) of the best move for roll r = 1…4, or 0xF when no move is legal.

## Practice UI (v1)

`./build/ur serve` (from the repo root) loads all value files (~1 GB, a few seconds) and
serves http://localhost:8765. Play against a bot; every one of your moves is rated by its
loss in win probability against the optimal move.

- Bot levels: softmax over move losses, P(move) ∝ exp(−loss_pts / T).
- Hints, per-move win% badges, win-probability bar and chart, move log with ratings.
- Accuracy = 100·exp(−avg loss / 0.4) — provisional, calibrated below.

Calibration (`ur calibrate 20000 ...`, tested strategy vs the optimal player, seats
alternated):

| strategy | avg loss / decision (pts) | best-move % | wins vs optimal | UI level |
|---|---|---|---|---|
| T=0.05 | 0.001 | 97.7% | 49.5% | |
| T=0.2 | 0.018 | 91.7% | 48.5% | |
| T=0.35 | 0.049 | 86.8% | 45.6% | Expert |
| T=0.75 | 0.159 | 76.7% | 36.2% | Strong |
| T=1.25 | 0.300 | 68.2% | 25.2% | Intermediate |
| T=1.75 | 0.419 | 62.4% | 17.3% | Casual |
| T=2.5 | 0.554 | 56.8% | 9.9% | Beginner |
| greedy | 1.028 | 36.2% | 4.2% | |
| random | 0.941 | 40.7% | 0.2% | Random |

Observation: average loss per decision × ~80 decisions per game ≈ win probability given
away, which matches the win rates. Random play's *average* loss is under 1 pt because
many decisions barely matter; that's why the first accuracy formula (100·e^(−avg/5))
gave a random player 83 and was replaced.

## External verification (2026-10-14)

First check against published work (done only after our solution and certification were
complete, at the author's request).

| quantity | ours | published | match |
|---|---|---|---|
| positions, light/dark symmetry removed | 137,870,097 non-terminal + 43,839 finished = **137,913,936** | RoyalUr.net: **137,913,936** (275,827,872 with both sides to move) | exact |
| same count, by formula | 137,913,936 | Numericana's formula Ur(7), evaluated: **137,913,936** (its printed table says 140,939,686, which its own formula doesn't give: apparently a slip on that page) | exact |
| first-player win probability, perfect play | 0.515404732508 ± 2.5e-12 | "Perfect play wins 0.5154 from the start position" (a project using RoyalUr.net's published Finkel lookup table) | to the 4 digits published |
| method | value iteration over "mini-games" split at scoring events, 64-bit floats | RoyalUr.net: value iteration, splitting at scoring events, 64-bit floats ("~3E-14%") | same approach |

Differences: they store positions in a sorted key map (12 B/entry, 1.6 GB; 5 h on an M1
after optimizations); we use a dense per-class index (8 B/state, 1.1 GB; ~14 min with 8
threads). We also certified the policy with interval iteration, which we haven't seen
published.

Sources: royalur.net/solved, royalur.net/blog/solved, github.com/davidemascolini/RoyalGameOfUr_DDQN
(README), numericana.com/answer/ur.htm, huggingface.co/sothatsit/RoyalUrModels.

**Full comparison with RoyalUr.net's published table** (download approved by the author):
`finkel_f64.rgu` from huggingface.co/sothatsit/RoyalUrModels (1,654,704,494 bytes,
SHA-256 6591260c998f70d20a6b80c895eb48951aa41ae5af07a6b65bdba41248234769; header: bell
path, four binary dice, 7 pieces, safe rosettes, rosettes grant rolls, captures don't,
training precision 2.84e-14 %). `ur import-rgu` (src/rgu.cpp) maps each of our states to
their key (format from the RoyalUr-Java/Python sources) and writes their values in our
format to `data/royalur/`.

| check | result |
|---|---|
| our 137,870,097 states found in their table | **all**, 0 missing (their other 21,919 entries are positions where the player to move has already lost) |
| start position | theirs 51.54047325085236 %, ours 0.515404732508 |
| max \|our value − theirs\| over all states | **5.2e-13** (our proven error bound: 2.4e-12) |
| best move from their values vs our certified policy (`policycheck`) | **551,480,388 / 551,480,388 identical** |

So two independent solutions agree completely.

## Practice UI v2 (2026-10-05)

- Ratings: Live / After the game (hides every rating tag and both players' stats until
  the game ends); win probability is a separate toggle.
- "Show best move after a mistake": banner naming the best move, with "Show on board".
- Review: click any move in the log to see the position before it with the played move
  (orange) and best move (green, dashed) marked; ◀ ▶ / arrow keys; "Play from here"
  rewinds the game to that decision with the same roll. **Undo** = rewind to your last
  decision.
- Ratings for both players (accuracy, avg loss, best %, total given away).
- Settings persist in the browser.
- (2026-10-14) "Show rule card scores": card points on each movable piece (★ = the card's
  choice) and a panel itemizing every legal move's score; also shown in review, next to
  the played and best moves.

## Teachable heuristics (first pass)

See `heuristics/README.md`. Summary: a memorable integer rule card plays at accuracy 64
(77% best moves) against perfect play; 5 concepts with exact weights reach 67 and 10
concepts reach 70. The dominant lessons: land on 8 whenever possible and never leave it
into danger; capture (especially early); take the side rosettes; avoid landing on 5–7;
keep pieces on 1–3 and 13 as reserves; pressure counts.

## Possible next steps

- Personalize heuristics: save UI games (server-side), categorize your mistakes by
  which card rule would have fixed them, and train on a player's actual weak spots.
- "Coach" in review: explain why the best move beats yours in terms of the card's rules.
- Explore strategy questions with `ur query` / `ur stats` (e.g. when is it right to
  give up the central rosette, how often captures are wrong).
- Optional cleanup: update the Command Line Tools and drop the codesign workaround.

## Release preparation (2026-12-08)

- README rewritten as the front page; `docs/RESULTS.md` written as the full write-up;
  this log moved from `PROGRESS.md`; MIT license; `tools/requirements.txt`.
- Build made portable: system C++ compiler by default, `codesign` only on macOS, and
  `-iquote src` instead of `-Isrc` (with `-Isrc`, `src/features.h` shadowed glibc's
  `<features.h>` and broke every Linux build, found by the new CI).
- GitHub Actions CI: `-Werror` build, `make test`, a solve and check of the games with
  up to 3 pieces, and `tools/verify_small.py`, on Ubuntu with g++ and clang++ (both
  pass) and on macOS.
- **Fresh-clone reproduction** of commit ebe302b on the M2 (36 min end to end): clean
  build, 26/26 tests, full solve (V(start) = 0.515404732508), `ur certify`: 526,203,867 /
  526,203,867 decisions certified (smallest margin 4.005e-11, widest bound 4.244e-12,
  |V − V*| ≤ 2.35e-12), `policycheck` 0 / 551,480,388 differences, values within
  1.3e-13 of the original solve and 5.3e-13 of RoyalUr.net's table, all 49 policy files
  byte-identical to the original run, and the independent Python verifier: ALL MATCH.
