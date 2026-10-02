#!/usr/bin/env python3
"""Independent check of the C++ solver on the smallest classes.

Everything here is written from the rules in CLAUDE.md without reusing the C++ code:
its own move generator, its own state enumeration, and a different algorithm
(policy iteration: evaluate a fixed policy by solving the linear system exactly, then
improve it until it is stable). Its values are then compared with `ur dump`.

  (1,1)          exact rational arithmetic (fractions)
  (1,2)+(2,1)    float64 dense linear solves (numpy)
  (2,2)          float64 dense linear solves (numpy)

Run from the repo root after `./build/ur solve 2`.
"""

import itertools
import subprocess
import sys
from fractions import Fraction

import numpy as np

ROSETTES = {4, 8, 14}
SHARED = set(range(5, 13))
WEIGHTS = [1, 4, 6, 4, 1]
EXIT = 15


def successors(s, roll):
    """Legal moves as (kind, next_state); kind is 'same' (extra turn), 'flip', 'win'."""
    mine, theirs, mw, tw = s
    froms = set(mine) | ({0} if mw > 0 else set())
    out = []
    for f in sorted(froms):
        t = f + roll
        if t > EXIT:
            continue
        nm = mine - {f}
        nmw = mw - (1 if f == 0 else 0)
        if t == EXIT:
            if not nm and nmw == 0:
                out.append(("win", None))
            else:
                out.append(("flip", (theirs, nm, tw, nmw)))
            continue
        if t in mine:
            continue
        capture = t in SHARED and t in theirs
        if capture and t in ROSETTES:
            continue
        nm = nm | {t}
        nt = theirs - {t} if capture else theirs
        ntw = tw + (1 if capture else 0)
        if t in ROSETTES:
            out.append(("same", (nm, nt, nmw, ntw)))
        else:
            out.append(("flip", (nt, nm, ntw, nmw)))
    return out


def class_states(x, y):
    squares = range(1, 15)
    def boards(k):
        for n in range(min(k, 14) + 1):
            for c in itertools.combinations(squares, n):
                yield frozenset(c)
    return [(a, b, x - len(a), y - len(b))
            for a in boards(x) for b in boards(y) if not (a & b & SHARED)]


def unscored(s):
    return len(s[0]) + s[2], len(s[1]) + s[3]


def flip(s):
    return (s[1], s[0], s[3], s[2])


def policy_iteration(states, known, zero, one, solve):
    """known: values of lower classes. Returns (values, optimal move sets)."""
    pos = {s: i for i, s in enumerate(states)}
    n = len(states)
    options = [[successors(s, r) for r in range(5)] for s in states]
    policy = [[0] * 5 for _ in states]

    def term_value(kind, nxt, V):
        if kind == "win":
            return one
        v = V[pos[nxt]] if nxt in pos else known[nxt]
        return v if kind == "same" else one - v

    while True:
        # Evaluate: V = b + A V, as rows of (coeffs, const).
        rows = []
        for i, s in enumerate(states):
            coeffs, const = {}, zero
            for r in range(5):
                w = Fraction(WEIGHTS[r], 16) if isinstance(one, Fraction) else WEIGHTS[r] / 16
                opts = options[i][r]
                if r == 0 or not opts:
                    kind, nxt = "flip", flip(s)
                else:
                    kind, nxt = opts[policy[i][r]]
                if kind == "win":
                    const += w
                    continue
                sign = 1 if kind == "same" else -1
                if kind == "flip":
                    const += w
                if nxt in pos:
                    j = pos[nxt]
                    coeffs[j] = coeffs.get(j, zero) + sign * w
                else:
                    const += sign * w * known[nxt]
            rows.append((coeffs, const))
        V = solve(rows, n)
        # Improve (only switch on a strict improvement, so ties don't cycle).
        changed = False
        best_sets = []
        for i, s in enumerate(states):
            sets = []
            for r in range(5):
                opts = options[i][r]
                if r == 0 or not opts:
                    sets.append(None)
                    continue
                vals = [term_value(k, nx, V) for k, nx in opts]
                m = max(vals)
                tol = 0 if isinstance(one, Fraction) else 1e-12
                if vals[policy[i][r]] < m - tol:
                    policy[i][r] = vals.index(m)
                    changed = True
                sets.append({j for j, v in enumerate(vals) if v >= m - tol})
            best_sets.append(sets)
        if not changed:
            return {s: V[i] for i, s in enumerate(states)}, best_sets


def solve_exact(rows, n):
    # Gaussian elimination over fractions on (I - A) V = b.
    M = [[Fraction(0)] * n + [c] for _, c in rows]
    for i, (coeffs, _) in enumerate(rows):
        M[i][i] += 1
        for j, a in coeffs.items():
            M[i][j] -= a
    for col in range(n):
        piv = next(r for r in range(col, n) if M[r][col] != 0)
        M[col], M[piv] = M[piv], M[col]
        p = M[col][col]
        M[col] = [v / p for v in M[col]]
        for r in range(n):
            if r != col and M[r][col] != 0:
                f = M[r][col]
                M[r] = [a - f * b for a, b in zip(M[r], M[col])]
    return [M[i][n] for i in range(n)]


def solve_float(rows, n):
    A = np.eye(n)
    b = np.zeros(n)
    for i, (coeffs, c) in enumerate(rows):
        b[i] = c
        for j, a in coeffs.items():
            A[i, j] -= a
    return list(np.linalg.solve(A, b))


def cpp_values(x, y):
    out = subprocess.run(["./build/ur", "dump", str(x), str(y)], capture_output=True,
                         text=True, check=True).stdout
    vals = {}
    for line in out.splitlines():
        a, b, mw, tw, v = line.split()
        a, b = int(a), int(b)
        s = (frozenset(q for q in range(1, 15) if a >> (q - 1) & 1),
             frozenset(q for q in range(1, 15) if b >> (q - 1) & 1), int(mw), int(tw))
        vals[s] = float(v)
    return vals


def compare(label, mine, cpp):
    if set(mine) != set(cpp):
        print(f"{label}: STATE SETS DIFFER ({len(mine)} vs {len(cpp)})")
        return False
    worst = max(abs(float(mine[s]) - cpp[s]) for s in mine)
    print(f"{label}: {len(mine)} states, max |python - c++| = {worst:.3e}")
    return worst < 1e-10


def main():
    ok = True
    known = {}

    states = class_states(1, 1)
    exact, best = policy_iteration(states, {}, Fraction(0), Fraction(1), solve_exact)
    ok &= compare("(1,1) exact", exact, cpp_values(1, 1))
    # Would the C++ values pick an exactly-optimal move everywhere?
    cpp = cpp_values(1, 1)
    bad = 0
    for i, s in enumerate(states):
        for r in range(1, 5):
            opts = successors(s, r)
            if not opts:
                continue
            vals = [1.0 if k == "win" else (cpp[n] if k == "same" else 1 - cpp[n])
                    for k, n in opts]
            if vals.index(max(vals)) not in best[i][r]:
                bad += 1
    print(f"(1,1) C++-derived moves that are not exactly optimal: {bad}")
    ok &= bad == 0
    known.update({s: float(v) for s, v in exact.items()})

    for x, y in [(1, 2), (2, 2)]:
        states = class_states(x, y) + (class_states(y, x) if x != y else [])
        vals, _ = policy_iteration(states, known, 0.0, 1.0, solve_float)
        ok &= compare(f"({x},{y})", {s: v for s, v in vals.items() if unscored(s) == (x, y)},
                      cpp_values(x, y))
        if x != y:
            ok &= compare(f"({y},{x})",
                          {s: v for s, v in vals.items() if unscored(s) == (y, x)},
                          cpp_values(y, x))
        known.update(vals)

    print("ALL MATCH" if ok else "MISMATCH")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
