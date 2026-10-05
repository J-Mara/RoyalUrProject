#!/usr/bin/env python3
"""Build a "rule ladder": teachable concepts added one at a time, greedily.

usage: python3 tools/ladder.py DATASET OUT_DIR [--steps N] [--games G]

Each concept is a group of terms (see tools/fit_terms.py for the term syntax). Starting
from nothing (= move the most advanced piece), each step adds the concept whose terms,
refitted together with everything chosen so far, lower the average loss on a decision
subsample the most. After each step the model is written to OUT_DIR/stepNN.model and
played against the optimal player with `ur heval` to measure real accuracy.
"""

import argparse
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from fit_terms import fit, subsample, term_column  # noqa: E402
from heuristics import load  # noqa: E402

CONCEPTS = {
    "capture": ["capture"],
    "landing map (value of each destination square)": [f"to={k}" for k in range(1, 16)],
    "moving map (value of moving off each square)": [f"from={k}" for k in range(0, 15)],
    "capture more eagerly when they have pieces waiting": ["capture*opp_waiting"],
    "don't leave 8 while you have pieces waiting": ["leave_central*my_waiting"],
    "leave 8 only to safety": ["leave_central*risk_to", "leave_central*behind_to"],
    "immediate danger at the destination": ["risk_to"],
    "long-term danger (opponents still behind)": ["behind_to", "behind_from"],
    "pressure on opponent pieces": ["pressure"],
    "pressure matters more early": ["pressure*opp_waiting"],
    "capture with advanced pieces": ["capture*from_pos"],
    "capture to rescue a piece in danger": ["capture*risk_from", "capture*behind_from"],
    "stepping into the shared row: depends on pieces waiting / danger":
        ["enters_shared*my_waiting", "enters_shared*behind_to"],
    "enter more eagerly with many waiting": ["enter*my_waiting"],
    "race: when ahead, less fighting": ["pressure*race", "capture*race"],
    "escape danger while pieces are still waiting": ["risk_from*my_waiting", "behind_to*my_waiting"],
    "move threatened pieces when landing safe": ["risk_from*behind_to"],
    "get pieces still chased into the end lane": ["to_end_lane*behind_from"],
}


def evaluate(d, terms, iters):
    if not terms:
        return d.avg_loss(np.zeros(d.rows)), np.zeros(0)
    raw = np.stack([term_column(d, t) for t in terms], 1)
    sd = raw.std(0) + 1e-6
    w = fit(d, ((raw - raw.mean(0)) / sd).astype(np.float32), iters=iters) / sd
    return d.avg_loss(raw @ w), w


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dataset")
    ap.add_argument("out_dir")
    ap.add_argument("--steps", type=int, default=10)
    ap.add_argument("--games", type=int, default=10000)
    ap.add_argument("--frac", type=float, default=0.1)
    a = ap.parse_args()
    os.makedirs(a.out_dir, exist_ok=True)
    ur = "./build-dev/ur" if os.path.exists("./build-dev/ur") else "./build/ur"

    names, cols, starts = load(a.dataset)
    d = subsample(cols, starts, frac=a.frac)
    chosen, terms = [], []
    base, _ = evaluate(d, terms, 300)
    print(f"step 0: move the most advanced piece — sample loss {base:.4f}", flush=True)
    for step in range(1, a.steps + 1):
        best = None
        for name, group in CONCEPTS.items():
            if name in chosen:
                continue
            loss, _ = evaluate(d, terms + group, 250)
            if best is None or loss < best[0]:
                best = (loss, name, group)
        loss, name, group = best
        chosen.append(name)
        terms += group
        loss, w = evaluate(d, terms, 400)
        path = os.path.join(a.out_dir, f"step{step:02d}.model")
        with open(path, "w") as out:
            out.write(f"# ladder step {step}: " + " | ".join(chosen) + "\n")
            for t, x in zip(terms, w):
                out.write(f"{x:.4f} {t}\n")
        res = subprocess.run([ur, "heval", str(a.games), path], capture_output=True, text=True).stdout.strip()
        print(f"step {step}: + {name}\n    sample loss {loss:.4f}   in play: {res}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
