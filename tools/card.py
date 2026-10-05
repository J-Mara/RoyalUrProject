#!/usr/bin/env python3
"""Fit a memorable rule card: small integer points, board split into zones.

usage: python3 tools/card.py DATASET OUT_MODEL [--games G]

Each card parameter is a named rule with an integer number of points; risks are counted
in sixteenths (the dice odds: a piece 1, 2, 3, 4 squares behind hits with 4, 6, 4, 1
out of 16). Points are found by integer coordinate descent on a decision subsample,
written as an `ur heval` model, and played against the optimal player.
"""

import argparse
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from fit_terms import fit, subsample, term_column  # noqa: E402
from heuristics import load  # noqa: E402

ZONES = {"start lane 1-3": [1, 2, 3], "4": [4], "5-7": [5, 6, 7], "8": [8],
         "9-12": [9, 10, 11, 12], "13": [13], "14": [14]}

# name -> (list of (model term, multiplier), starting points)
CARD = {}
for z, sqs in ZONES.items():
    CARD[f"land on {z}"] = ([(f"to={k}", 1) for k in sqs], 0)
CARD["bear off"] = ([("to=15", 1)], 0)
CARD["enter a piece"] = ([("from=0", 1)], 0)
for z, sqs in ZONES.items():
    CARD[f"move a piece off {z}"] = ([(f"from={k}", 1) for k in sqs], 0)
CARD["capture"] = ([("capture", 1)], 6)
CARD["leaving 8: per 16th of risk where you land"] = ([("leave_central*risk_to", 16)], -1)
CARD["leaving 8: per opponent piece still behind where you land"] = ([("leave_central*behind_to", 1)], 0)
CARD["per 16th of hitting chance you create (pressure)"] = ([("pressure", 16)], 0)
CARD["per 16th of risk where you land"] = ([("risk_to", 16)], 0)
CARD["capture when they have pieces waiting: per waiting piece"] = ([("capture*opp_waiting", 7)], 0)
CARD["enter when you have pieces waiting: per waiting piece"] = ([("enter*my_waiting", 7)], 0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dataset")
    ap.add_argument("out")
    ap.add_argument("--games", type=int, default=20000)
    ap.add_argument("--frac", type=float, default=0.15)
    ap.add_argument("--scale", type=float, default=20,
                    help="largest |points| when rounding the smooth fit (the starting card)")
    a = ap.parse_args()

    names, cols, starts = load(a.dataset)
    d = subsample(cols, starts, frac=a.frac)
    keys = list(CARD)
    cols_ = []
    for k in keys:
        col = np.zeros(d.rows)
        for term, mult in CARD[k][0]:
            col += mult * term_column(d, term)
        cols_.append(col)
    X = np.stack(cols_, 1)
    # Start from a smooth fit, rescaled so the largest weight is `scale` points, rounded.
    sd = X.std(0) + 1e-6
    smooth = fit(d, ((X - X.mean(0)) / sd).astype(np.float32)) / sd
    print(f"smooth fit: {d.avg_loss(X @ smooth):.4f}", flush=True)
    w = np.round(smooth * a.scale / np.abs(smooth).max())
    best = d.avg_loss(X @ w)
    print(f"rounded start (max {a.scale:g}): {best:.4f}", flush=True)
    for sweep in range(12):
        improved = False
        for i in range(len(keys)):
            for delta in (-1, 1, -2, 2):
                v = w[i] + delta
                trial = w.copy()
                trial[i] = v
                loss = d.avg_loss(X @ trial)
                if loss < best - 1e-5:
                    best, w, improved = loss, trial, True
        print(f"sweep {sweep + 1}: sample loss {best:.4f}", flush=True)
        if not improved:
            break

    with open(a.out, "w") as out:
        out.write("# rule card fitted by tools/card.py (integer points, zones)\n")
        for k, v in zip(keys, w):
            out.write(f"#   {int(v):+3d}  {k}\n")
        for k, v in zip(keys, w):
            if v == 0:
                continue
            for term, mult in CARD[k][0]:
                out.write(f"{v * mult:g} {term}\n")
    print("\nRule card:")
    for k, v in zip(keys, w):
        print(f"  {int(v):+3d}  {k}")
    ur = "./build-dev/ur" if os.path.exists("./build-dev/ur") else "./build/ur"
    print(f"\nin play vs optimal ({a.games} games):", flush=True)
    subprocess.run([ur, "heval", str(a.games), a.out], check=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
