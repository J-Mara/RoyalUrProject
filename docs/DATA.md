# Solved tables: download and file formats

The solved game can be downloaded instead of computed. Each release ships:

| asset | contents | download | unpacked |
|---|---|---|---|
| `ur-finkel-policy.tar.xz` | `policy_X_Y.bin`: the certified best move for every position and roll | 24 MB | 263 MB |
| `ur-finkel-values.tar.xz` | `values_X_Y.bin`: the win probability of every position | 908 MB | 1.1 GB |
| `solve.log`, `certify.log` | output of the runs that produced the tables | small | |
| `SHA256SUMS` | checksums of all of the above | | |

```bash
tools/fetch_tables.sh            # both; or `policy` / `values` for one of them
./build/ur check 7               # Bellman residual of the values, V(start)
./build/ur policycheck           # the policy is the argmax of the values everywhere
```

`./build/ur certify` re-proves the policy from scratch (~25 min). The tables in release
v1.0.0 are the ones described in [RESULTS.md](RESULTS.md).

## Positions, classes and indices

A position is always seen by the player about to move ("me", side 0) against the
opponent (side 1). Path squares are numbered 1–14 for each side: 1–4 private, 5–12
shared (the same physical squares for both sides), 13–14 private; 0 is "waiting to
enter" and 15 "borne off".

Positions are grouped into **classes (x, y)**: I have x pieces not yet borne off, the
opponent y (1 ≤ x, y ≤ 7). File `values_X_Y.bin` / `policy_X_Y.bin` holds class (X, Y),
one entry per position, in index order. Within a class the index orders positions by

1. the shared row (squares 5..12) read as a base-3 number, square 5 least significant,
   digit 0 = empty, 1 = mine, 2 = the opponent's;
2. then my private-square mask (squares 1–4 as bits 0–3, 13–14 as bits 4–5), counting
   only masks that fit beside my shared pieces (at most x pieces in all), in increasing
   order;
3. then the opponent's private mask, the same way.

Waiting counts follow from the class (waiting = x − pieces on the board). Every index is
a valid position. The reference implementation is `Indexer` in
[src/index.h](../src/index.h); `./build/ur dump X Y` prints a class as text (both
boards as 14-bit masks, both waiting counts, the value), and `./build/ur query` shows
any single position.

## File formats

Both file types: a 32-byte little-endian header, then one entry per position.

| offset | type | field |
|---|---|---|
| 0 | 4 bytes | magic: `URV1` (values) or `URP1` (policy) |
| 4 | uint32 | format version, 1 |
| 8 | uint32 | x |
| 12 | uint32 | y |
| 16 | uint64 | number of entries (the class size) |
| 24 | uint64 | reserved, 0 |

- **Values** (`URV1`): IEEE-754 double, little-endian: the probability that the player
  to move wins, before rolling, with perfect play by both sides. Proven within
  2.5×10⁻¹² of the exact value.
- **Policy** (`URP1`): uint16, little-endian. Bits 4(r−1) … 4(r−1)+3 hold the square
  the best move starts from for roll r = 1…4 (0 = enter a piece), or 15 if there is no
  legal move. A roll of 0 always passes. Every stored best move is certified strictly
  optimal (no ties exist).

Example, without this project's code: the start position (empty board, 7 pieces waiting
each) is index 0 of class (7, 7).

```python
import struct
with open("data/values_7_7.bin", "rb") as f:
    magic, version, x, y, count, _ = struct.unpack("<4sIIIQQ", f.read(32))
    (start,) = struct.unpack("<d", f.read(8))
print(magic, x, y, count, start)   # b'URV1' 7 7 18746644 0.515404732508472
```
