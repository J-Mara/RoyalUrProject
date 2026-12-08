# Teachable heuristics: first pass

Goal: rules a person can apply at the board that raise accuracy (100·e^(−avg loss/0.4),
as in the practice UI) from the 50s–60s into the 70s.

## How these were found

1. `ur dataset 10000 0.75 data/heur/strong.bin`: 10,000 games between two Strong bots
   (softmax T = 0.75), so positions look like real play. Every decision with 2+ legal
   moves (1.65M) is stored with each candidate move's loss (from the certified solution)
   and human-visible features (`src/features.h`): capture, rosettes, entering, bearing
   off, risk at the destination (chance the opponent's next roll hits it, from the 1-4-6-4-1
   dice odds), opponents still behind a square, pressure on opponent pieces, etc.
2. `tools/heuristics.py`: how often simple rules pick the best move.
3. `tools/ladder.py`: concepts added one at a time, each step the concept that helps most.
4. `tools/card.py`: a memorable card with integer points and the board split into zones.
5. Every model was then played against the optimal player with `ur heval` (20,000 games),
   so the accuracies below are real in-game numbers, not fits.

## Results (in play, against perfect play)

| player | avg loss / decision | best moves | accuracy |
|---|---|---|---|
| random moves | 0.94 | 41% | 10 |
| "capture > rosette > bear off > advance" | 1.03 | 36% | 8 |
| the author (a few UI games) | | ~70s % | 50s–60s |
| simple 7-number point system | 0.21 | 75% | 60 |
| **rule card below** | **0.177** | **77%** | **64** |
| ladder step 5 (5 concepts, exact weights) | 0.162 | 78% | 67 |
| ladder step 10 (10 concepts, exact weights) | 0.143 | 79% | **70** |
| board map + 22 extra terms (`squares_plus.model`) | 0.140 | 79% | 70 |
| Strong bot / Expert bot | 0.159 / 0.049 | 77% / 87% | 67 / 88 |

The 70s are reachable with this kind of reasoning, but it takes ~10 concepts with
well-tuned weights; a card simple enough to add up at the board gets about 64.

## The big principles (how often the rule's move is best, when it matters)

| principle | best move follows it | what ignoring it costs |
|---|---|---|
| **Land on the central rosette (8) when you can** | 95.5% | ~4.9 pts avg |
| **Don't move off 8** (unless where you land is safe) | 94.3% | ~7.9 pts avg |
| **Capture when you can** | 74% | ~1.9 pts avg |
| **Take a rosette (extra turn)** | 71% | ~1.5 pts avg |
| Bear off when you can | only 33% | bearing off is often *not* urgent |
| Step from the start lane (1–4) into the shared row | only 32% | usually wait — except from 4 |

## The rule card (64 accuracy)

Score each legal move by adding the points that apply, then play the highest score
(ties: move the most advanced piece). Risk is counted in sixteenths: an opponent piece
1, 2, 3 or 4 squares behind a square hits it with 4, 6, 4 or 1 chances in 16.

**Where the piece lands**

| square | 1–3 | 4 | 5–7 | 8 | 9–12 | 13 | 14 | off |
|---|---|---|---|---|---|---|---|---|
| points | +2 | +12 | −4 | **+28** | 0 | +6 | +10 | +4 |

**Which piece moves**

| moving off | start (enter) | 1–3 | 4 | 5–7 | 8 | 9–12 | 13 | 14 |
|---|---|---|---|---|---|---|---|---|
| points | +3 | −2 | +3 | +3 | +1 | +1 | −5 | +3 |

**Extras**

- **Capture: +24**, plus 1 per opponent piece waiting to enter.
- **Leaving 8: −6 per sixteenth of risk** where you land, and **−3 per opponent piece**
  that is still behind where you land (on the board or waiting). In practice: leave 8
  only for a square nobody can reach.
- **Pressure: +1 per sixteenth** of chance you'll have to hit an opponent piece after
  the move (your pieces 1–4 squares behind theirs in the shared row).

What the numbers say in words:

1. **8 is the most valuable square on the board**, worth more than a capture, and
   giving it up into danger is the costliest common mistake.
2. **Captures are next**, and better early (when they still have pieces to bring in).
3. **The side rosettes 4 and 14 are worth taking** (about half of 8), for the extra turn.
4. **5–7 is the danger zone**: landing there costs points, getting a piece out of it
   gains them.
5. **Pieces on 1–3 and on 13 are fine where they are**: they're safe, and moving
   exposed pieces is usually more urgent. A piece on 13 needs exactly a 2 to bear off;
   moving it to 14 just to wait again rarely helps.
6. **Pressure is a real asset**: a piece sitting 1–4 squares behind an opponent's piece
   (especially 2 behind: 6/16) is a threat they must deal with.

## Caveats

- Positions come from Strong-vs-Strong games; your games may contain different
  situations. The accuracies above are measured against the perfect bot.
- Adding up ~5 numbers per candidate move is work at the board; the principles above
  are the part to internalize, the card is for checking yourself while learning.
- What will help *you* most depends on your own mistakes, which needs your games
  (see possible next steps in docs/lab-notebook.md).

## Files

- `card.model`: the rule card (`./build/ur heval 20000 heuristics/card.model`).
- `ladder_step05.model`, `ladder_step10.model`: exact-weight ladder models.
- `squares.model`, `squares_plus.model`, `v1.model` (+ `.terms`): other experiments.
- Re-create the dataset with `./build/ur dataset 10000 0.75 data/heur/strong.bin`.
