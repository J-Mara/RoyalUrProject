# The Royal Game of Ur, solved and certified

This document describes how the optimal policy for the Royal Game of Ur (Finkel rules)
was computed, how its optimality was proven, and how the result was checked, internally
and against an independent published solution. The chronological development log, with
every intermediate result, is in [lab-notebook.md](lab-notebook.md).

## Results at a glance

| | |
|---|---|
| Non-terminal positions (player to move's view) | 137,870,097 |
| Decisions (position × roll with ≥ 2 legal moves) | 526,203,867 |
| First player's win probability, both sides perfect | **0.515404732508 ± 2.5×10⁻¹²** |
| Decisions whose best move is certified strictly optimal | **526,203,867 / 526,203,867** |
| Smallest gap between best and second-best move | 4.0×10⁻¹¹: every decision has a unique best move |
| Proven error of every stored win probability | ≤ 2.42×10⁻¹² |
| Max difference from RoyalUr.net's published table | 5.2×10⁻¹³ over all positions |
| Best move vs. RoyalUr.net's table | identical in all 551,480,388 (position, roll) pairs |
| Solve / certify time (Apple M2, 8 threads) | ~14 min / ~25 min, peak memory ~1.1 GB / ~2.3 GB |

## 1. Rules and conventions

Finkel rules: 2 players, 7 pieces each, four binary dice (rolls 0–4 with probabilities
1, 4, 6, 4, 1 out of 16). Each piece travels path squares 1–14 and then bears off with
an exact roll. Squares 1–4 and 13–14 are private to each player; 5–12 are shared.
Rosettes are 4, 8 and 14; landing on one grants another roll, and a piece on a rosette
cannot be captured (only 8 is shared). Landing on an opponent piece on any other shared
square sends it back. A player must move if any move is legal; otherwise, or on a roll
of 0, the turn passes. The first player to bear off all 7 pieces wins.

A position is always stored from the point of view of the player about to move: a
14-bit occupancy mask per side plus each side's count of pieces waiting to enter.

## 2. The state space and its numbering

Positions split into **classes** (x, y): the player to move has x pieces not yet borne
off, the opponent y (1 ≤ x, y ≤ 7). A borne-off piece never returns, so moves only stay
in a class, cross to its mirror (y, x) when the turn passes, or bear off into a class
with one fewer piece. Solving pairs {(x, y), (y, x)} in increasing order of x + y
therefore only ever needs pairs that are already solved.

Each class is numbered densely (`src/index.h`): the shared row as a base-3 number
(empty / mine / theirs), then each side's private-square mask among the masks that fit
beside the shared pieces; waiting counts follow from the class. Every index is a real
position, and an index is a few table lookups. The whole game is 137,870,097 doubles,
1.1 GB. (A naive mixed-radix encoding would need 1.72 billion slots.)

Counting check: adding the 43,839 finished positions gives **137,913,936**, matching
RoyalUr.net's count after removing light/dark symmetry, and Numericana's counting
formula evaluated for 7 pieces.

## 3. Solving

V(s), the probability that the player to move in s wins before rolling, satisfies

    V(s) = Σ_r p(r) · best_r(s)
    best_r(s) = max over legal moves m of
                  V(s')       if m lands on a rosette (same player moves again)
                  1           if m bears off the mover's last piece
                  1 − V(s')   otherwise (s' as seen by the opponent)
              = 1 − V(flip s)  if there is no legal move (or r = 0)

Within a pair, captures and passes create cycles, so each pair is solved by in-place
value iteration (Gauss-Seidel sweeps, multithreaded for large classes) until no value
changes by more than 10⁻¹³; 55–260 sweeps per pair. The best move for any position and
roll is the argmax above.

First-player win probability of the k-piece game (class (k, k), all pieces waiting):

| k | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| V | 0.530050 | 0.518573 | 0.516201 | 0.516159 | 0.516026 | 0.515732 | **0.515405** |

## 4. Certification: proving the policy optimal

Value iteration gives approximate values. A move is *proven* best only if the value
error is smaller than half the gap to the next move, and "the iteration stopped
changing" is not by itself a bound on the error. The policy was therefore certified
separately (`src/certify.h`).

**The game ends with probability 1 under any strategies.** From any position, consider
the opponent rolling 0 each turn and the mover rolling a number that has a legal move.
Such a roll always exists: if the lead piece is on 11 or beyond, the exact bear-off roll
works; otherwise at most one of the rolls 1–4 is blocked (only by an opponent piece on
the central rosette); with no piece on the board, entering is always legal. Each move
adds at least one square of progress (at most 7 × 15 in total) and nothing can capture
the mover, so the game ends within 210 turns with probability at least (1/16)²¹⁰,
whatever either side chooses. This makes the game a stopping game: the true values V\*
exist, are the unique solution of the equation above, and playing the move with the
highest V\*-value is optimal.

**Interval iteration.** Keep bounds lo(s) ≤ V\*(s) ≤ hi(s), starting at [0, 1], and
apply the update to the bounds: an extra-turn successor contributes [lo, hi], an
opponent-to-move successor [1 − hi, 1 − lo], bearing off the last piece [1, 1]. The
update is monotone, so bounds that contain V\* before an update contain it afterwards,
regardless of the order positions are updated in or which (old or new) bounds a
parallel sweep reads. Each new lower bound is lowered, and each upper bound raised, by
10⁻¹⁴ to cover floating-point rounding: one update is about ten IEEE-754 double
operations on numbers no larger than 16, whose total rounding error is below 10⁻¹⁵.

**The certificate.** A decision is certified when the best move's lower bound exceeds
every other move's upper bound; that move is then strictly optimal for V\* itself.

| | |
|---|---|
| Decisions certified | 526,203,867 of 526,203,867 |
| Smallest certified margin | 4.005×10⁻¹¹ |
| Widest final bound, hi − lo | 4.24×10⁻¹² |
| Value-iteration solution vs. the bounds | inside them everywhere; within 2.42×10⁻¹² of V\* |
| Certified policy vs. value-iteration argmax | identical in all 551,480,388 (position, roll) pairs |

The certified best moves are written to `data/policy_X_Y.bin` (2 bytes per position:
the from-square of the best move for each roll 1–4, 0 = enter; 263 MB in total).

**What the proof rests on.** It is a computer-assisted proof, conditional on (1) the
rules engine implementing the rules correctly, (2) the certifier code being correct,
and (3) the rounding-error estimate above, which was derived by hand rather than
machine-checked. (1) and (2) are covered by the tests and checks in section 5,
including full agreement with an independent solution. A stricter version would save
the final bounds and check them with a small separate program using exact or
directed-rounding arithmetic.

As far as a literature search found (October 2026), published solutions of the game
rely on value-iteration convergence; no published certificate of this kind was found,
though that is not proof that none exists. The technique itself, interval iteration
for stochastic games, is standard in probabilistic model checking.

## 5. Verification

**Internal**

1. **Rules engine**: targeted tests for every rule, and a differential test against an
   independent per-piece implementation over 20,000 random games (3.1 million moves,
   310k captures, 518k extra turns, 254k passes). Deliberately injected rule bugs were
   caught.
2. **Numbering**: brute-force bijection check on every class up to 4 pieces per side,
   and an index → position → index round trip over all 137,870,097 positions.
3. **Independent solver**: `tools/verify_small.py` re-implements the rules in Python and
   solves the smallest classes by policy iteration (a different algorithm): the 1-piece
   game in exact rational arithmetic, matching to 4×10⁻¹⁴ with every move exactly
   optimal; the 2-piece classes in floating point, matching to 1.2×10⁻¹³.
4. **Consistency**: the largest Bellman residual over all positions is 8.1×10⁻¹⁴; a
   re-solve at a 50× tighter tolerance changes no value by more than 5.1×10⁻¹³.
5. **Simulation**: 1.2 million games of optimal self-play match the predicted 0.5154
   (z ≈ −0.84), and games from 200 random positions give mean z² ≈ 1, as correct values
   predict.

**External**

RoyalUr.net has published a solution of the same rules, computed independently
(value iteration over the same mini-game structure). Their full-precision table
(`finkel_f64.rgu`, MIT-licensed, huggingface.co/sothatsit/RoyalUrModels, SHA-256
`6591260c…34769`) was compared position by position (`ur import-rgu`):

- all 137,870,097 of our positions are in their table (their other 21,919 entries are
  positions where the player to move has already lost);
- the start position is 51.54047325085236 % in theirs, 0.515404732508 in ours;
- no value differs by more than 5.2×10⁻¹³;
- the best move from their values equals our certified move in all 551,480,388
  (position, roll) pairs.

This comparison was made only after our solution and certification were complete; the
solution was developed without consulting published results.

## 6. Strategy findings

- **Every decision has a unique best move.** The two closest calls differ by 5.1×10⁻¹¹
  and 4.0×10⁻¹¹ in win probability (e.g. `ur query 1,2,3,4,7,12,13 13 0 0`, roll 2:
  4→6 beats 12→14).
- **The first-player advantage shrinks with more pieces**, from 53.0 % with one piece
  to 51.5 % with seven.
- **Most decisions matter little, a few matter a lot**: 68 % of decisions have a
  best-vs-second gap above 1 percentage point, 0.4 % below 0.01 points.
- **Teachable heuristics** (see [heuristics/README.md](../heuristics/README.md)): the
  central rosette dominates (land on 8 when possible: best 95.5 % of the time; leaving
  it is wrong 94 % of the time); capture when possible (74 %); take the side rosettes;
  avoid landing on 5–7. An integer "rule card" a person can apply at the board plays at
  64 accuracy (77 % best moves) against perfect play; ten weighted concepts reach about
  70.

## 7. Reproducing

The tables themselves can be downloaded (`tools/fetch_tables.sh`, formats in
[DATA.md](DATA.md)) and checked with `./build/ur check 7` and `./build/ur policycheck`.
To recompute everything instead:

```bash
make && make test                 # ~5 s
./build/ur solve 7                # ~14 min on 8 cores, writes data/values_*.bin (1.1 GB)
./build/ur check 7                # Bellman residual, V(start)
./build/ur certify                # ~25 min, writes data/policy_*.bin, prints the certificate
./build/ur policycheck            # certified policy vs. value-iteration argmax
python3 tools/verify_small.py     # independent Python solver (needs numpy)
```

To repeat the external comparison, download `finkel_f64.rgu` from
huggingface.co/sothatsit/RoyalUrModels and run

```bash
./build/ur import-rgu finkel_f64.rgu data/royalur
python3 tools/compare_values.py data data/royalur
for f in data/policy_*.bin; do ln -sf ../$(basename $f) data/royalur/; done
UR_DATA=data/royalur ./build/ur policycheck
```
