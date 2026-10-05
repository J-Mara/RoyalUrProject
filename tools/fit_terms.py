#!/usr/bin/env python3
"""Fit point values for a hand-picked list of heuristic terms, then test them in play.

usage: python3 tools/fit_terms.py DATASET TERMS_FILE OUT_MODEL [--games N] [--scale S]

TERMS_FILE lists one term per line: a feature name or a product "a*b" (see
src/features.h); '#' starts a comment. Weights are fitted on a 20% subsample of the
dataset's decisions by minimizing a smoothed expected loss, rescaled so the largest is
`scale` points, rounded to integers, written to OUT_MODEL (the `ur heval` model format),
and the rounded model is evaluated with `./build-dev/ur heval` (or ./build/ur).
"""

import argparse
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from heuristics import Decisions, load  # noqa: E402


def subsample(cols, starts, frac=0.2, seed=1):
    full = Decisions(cols, starts)
    keep = (np.random.default_rng(seed).random(full.n) < frac)[full.group]
    sub = {k: v[keep] for k, v in cols.items()}
    dec = sub["decision"]
    st = np.flatnonzero(np.r_[True, dec[1:] != dec[:-1]])
    return Decisions(sub, st)


def term_column(d, term):
    """A term is a product of features, from=K and to=K (as in `ur heval` model files)."""
    col = np.ones(d.rows)
    from_sq = np.round(d.c["from_pos"] * 14)
    to_sq = np.minimum(from_sq + d.c["roll"], 15)
    for part in term.split("*"):
        if part.startswith("from="):
            col = col * (from_sq == int(part[5:]))
        elif part.startswith("to="):
            col = col * (to_sq == int(part[3:]))
        else:
            col = col * d.c[part]
    return col


def fit(d, X, iters=500):
    loss = d.c["loss"].astype(np.float32)
    grp, st = d.group, d.starts
    w = np.zeros(X.shape[1], np.float32)
    m = np.zeros_like(w)
    v = np.zeros_like(w)
    for it in range(iters):
        tau = max(0.05, 0.99 ** it)
        s = (X @ w) / tau
        s -= np.maximum.reduceat(s, st)[grp]
        e = np.exp(s)
        p = e / np.add.reduceat(e, st)[grp]
        el = np.add.reduceat(p * loss, st)
        g = X.T @ (p * (loss - el[grp]) / tau) / d.n
        m = 0.9 * m + 0.1 * g
        v = 0.999 * v + 0.001 * g * g
        w -= 0.05 * (m / (1 - 0.9 ** (it + 1))) / (np.sqrt(v / (1 - 0.999 ** (it + 1))) + 1e-8)
    return w


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dataset")
    ap.add_argument("terms")
    ap.add_argument("out")
    ap.add_argument("--games", type=int, default=20000)
    ap.add_argument("--scale", type=float, default=10,
                    help="largest weight in points after rounding; 0 = keep exact weights")
    a = ap.parse_args()

    terms = []
    for line in open(a.terms):
        line = line.split("#")[0].strip()
        if line:
            terms.append(line)
    names, cols, starts = load(a.dataset)
    d = subsample(cols, starts)
    raw = np.stack([term_column(d, t) for t in terms], 1)
    sd = raw.std(0) + 1e-6
    X = ((raw - raw.mean(0)) / sd).astype(np.float32)
    w = fit(d, X) / sd  # back to raw-feature units (a constant shift never changes the argmax)
    print(f"fitted ({len(terms)} terms): avg loss {d.avg_loss(raw @ w):.4f} on {d.n} decisions")
    pts = np.round(w * a.scale / np.abs(w).max()) if a.scale > 0 else np.round(w, 3)
    print(f"{'rounded to points (max %g)' % a.scale if a.scale > 0 else 'exact weights'}: "
          f"avg loss {d.avg_loss(raw @ pts):.4f}")
    with open(a.out, "w") as out:
        out.write(f"# fitted by tools/fit_terms.py from {a.terms}\n")
        for t, p, x in zip(terms, pts, w):
            if p != 0:
                out.write(f"{p:g} {t}\n")
            print(f"  {p:+4g}  {t:<28} (fitted {x:+.3f})")
    ur = "./build-dev/ur" if os.path.exists("./build-dev/ur") else "./build/ur"
    print(f"in play vs optimal ({a.games} games):", flush=True)
    subprocess.run([ur, "heval", str(a.games), a.out], check=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
