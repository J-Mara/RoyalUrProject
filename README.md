# The Royal Game of Ur, solved and certified

The best move in every position of the Royal Game of Ur (Irving Finkel's rules), with a
proof that each one is optimal, and a practice app that rates your moves against it.

- **Solved:** all 137,870,097 positions, by value iteration, in about 14 minutes on a
  laptop. With perfect play the first player wins **51.5404732508 %** of games.
- **Certified:** interval iteration proves that the stored best move is strictly
  optimal in all 526,203,867 decisions (position × roll). There are no ties anywhere:
  the closest call is separated by 4×10⁻¹¹.
- **Independently confirmed:** RoyalUr.net's published solution agrees with ours on
  every position (values within 5×10⁻¹³) and on the best move in all 551,480,388
  (position, roll) pairs.
- **Practice app:** play a bot of adjustable strength in the browser, get every move
  rated, review mistakes, and see a learnable rule card's advice.
- **Teachable heuristics:** what the perfect policy says a human should do, measured.

The full write-up (method, proof, verification) is in [docs/RESULTS.md](docs/RESULTS.md).

## Rules

Two players, seven pieces each, four binary dice (0–4, probabilities 1:4:6:4:1 out of
16). Pieces enter, travel 14 squares (4 private, 8 shared, 2 private) and bear off with
an exact roll. Landing on a rosette (squares 4, 8, 14) gives another roll, and a piece
on a rosette is safe; landing on an opponent elsewhere in the shared row sends it back.
You must move if you can. First to bear off all seven wins. The precise statement the
code implements is in [CLAUDE.md](CLAUDE.md#rules-finkel-ruleset--the-source-of-truth).

## Quick start

Requirements: a C++17 compiler and `make` (macOS or Linux), about 3 GB of free memory,
and 1.5 GB of disk for the solved tables. Python 3 with numpy for the analysis scripts
(`pip install -r tools/requirements.txt`).

```bash
make && make test        # build, then 26 tests (~5 s)
tools/fetch_tables.sh    # download the solved tables (932 MB, checksummed) into data/
./build/ur serve         # practice app at http://localhost:8765 (run from the repo root)
```

Or compute the tables yourself instead of downloading them:

```bash
./build/ur solve         # solve the full game: ~14 min on 8 cores, writes data/ (1.1 GB)
./build/ur certify       # prove the policy optimal and write it out (~25 min)
```

Only want the best moves? `tools/fetch_tables.sh policy` is a 24 MB download. The
tables' formats are documented in [docs/DATA.md](docs/DATA.md), so they can be used
without this project's code.

Look at any position: your pieces' squares, the opponent's, then how many of each are
waiting to enter (`-` for none).

```console
$ ./build/ur query 1,6 5,9 2 2
O  waiting 2  finished 3
   *...  *.
   OX.*O...
   *..X  *.
X  waiting 2  finished 3  (X to move)
class (4,4), index 143459, P(X wins) = 0.509212707
roll 1 (p= 4/16):  *1->2 0.436742  6->7 0.425356
roll 2 (p= 6/16):  0->2 0.460093  1->3 0.455214  *6->8+ 0.540589
roll 3 (p= 4/16):  0->3 0.479821  *1->4+ 0.542731  6->9x 0.502259
roll 4 (p= 1/16):  *0->4+ 0.563320  1->5x 0.561617  6->10 0.400910
(* best within 1e-12, x capture, + extra turn; values are P(X wins))
```

Run `./build/ur` with no arguments for all commands (simulation, statistics, heuristic
evaluation, table import, and more).

## The practice app

`./build/ur serve` starts a local server (127.0.0.1 only) that loads the solved values
and serves a browser UI:

![The practice app mid-game: board with move win probabilities and rule-card scores, a
mistake explained, both players' ratings, and the rule card's breakdown of each
move](docs/practice-app.jpg)

- play a bot at seven calibrated strengths, from perfect down to random, each labelled
  with its measured win rate against perfect play;
- every move rated (Best … Blunder) by how much win probability it gave up, with an
  accuracy score for both players; ratings can be live or hidden until the game ends;
- hints, per-move win probabilities, the best move after a mistake, review of any past
  move with the played and best moves marked, undo, and "play from here";
- the rule card's score for every legal move, itemized.

All rules and values come from the C++ engine; the page only draws, rolls the dice and
keeps score.

## How it works

1. **Rules engine** (`src/ur.*`): positions from the mover's point of view, tested
   against an independent implementation over 20,000 random games.
2. **Numbering** (`src/index.*`): positions are grouped by how many pieces each side
   still has to bear off, and numbered densely within each group (8 bytes per
   position, no gaps).
3. **Solver** (`src/solver.*`): multithreaded value iteration, group pairs in an order
   where everything a pair depends on is already solved.
4. **Certifier** (`src/certify.*`): interval iteration with rounding slack; a decision is
   certified when the best move's lower bound beats every other move's upper bound.
5. **Checks**: an independent Python solver (`tools/verify_small.py`, exact arithmetic
   on the smallest game), Monte Carlo play, and a position-by-position comparison with
   RoyalUr.net's table (`src/rgu.*`).

Details and numbers: [docs/RESULTS.md](docs/RESULTS.md).

## Repository layout

| path | contents |
|---|---|
| `src/` | engine, numbering, solver, certifier, simulation, heuristics, web server, `ur` CLI |
| `tests/` | unit, differential and regression tests (`make test`) |
| `web/` | the practice app (plain HTML/CSS/JS, no build step) |
| `tools/` | Python: independent verifier, value comparison, heuristic fitting |
| `heuristics/` | fitted rule card and other heuristic models, with [their write-up](heuristics/README.md) |
| `docs/` | [RESULTS.md](docs/RESULTS.md) (write-up), [DATA.md](docs/DATA.md) (table formats), [lab-notebook.md](docs/lab-notebook.md) (development log) |
| `data/` | solved tables, downloaded or generated (not committed) |

## Related work

- [RoyalUr.net](https://royalur.net/solved) solved this and other rule sets
  independently and publishes its lookup tables
  ([Hugging Face](https://huggingface.co/sothatsit/RoyalUrModels), MIT). Our solution
  was built without consulting it and compared against it afterwards; the table import
  in `src/rgu.cpp` follows the file format of their open-source
  [RoyalUr-Java](https://github.com/RoyalUr/RoyalUr-Java) library.
- Irving Finkel's reconstruction of the rules from a cuneiform tablet in the British
  Museum.
- [Numericana](https://numericana.com/answer/ur.htm) counts the game's positions.

## How this was made

Built in October 2026 by J-Mara with [Claude Code](https://claude.com/claude-code), an
AI coding agent, which wrote most of the code under the author's direction; the agent's
project instructions are in [CLAUDE.md](CLAUDE.md) and the development log in
[docs/lab-notebook.md](docs/lab-notebook.md).

## License

[MIT](LICENSE).
