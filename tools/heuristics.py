#!/usr/bin/env python3
"""Explore teachable heuristics on a decision dataset from `ur dataset`.

usage: python3 tools/heuristics.py data/heur/strong.bin

Prints:
  1. baselines (random move, always the most advanced piece, ...)
  2. how often simple rules ("capture when you can", ...) pick the best move, and what
     following them costs
  3. a fitted point system: integer points per feature, chosen to minimize the average
     loss of "play the move with the most points" on the dataset
"""

import sys

import numpy as np

BINARY = ["capture", "rosette", "central", "leave_central", "enter", "bear_off",
          "to_end_lane", "enters_shared"]


def load(path):
    names = open(path + ".names").read().split()
    data = np.fromfile(path, dtype=np.float32).reshape(-1, len(names))
    cols = {n: data[:, i].astype(np.float64) for i, n in enumerate(names)}
    dec = cols["decision"].astype(np.int64)
    starts = np.flatnonzero(np.r_[True, dec[1:] != dec[:-1]])
    return names, cols, starts


class Decisions:
    def __init__(self, cols, starts):
        self.c = cols
        self.starts = starts
        self.n = len(starts)
        self.rows = len(cols["loss"])
        self.group = np.repeat(np.arange(self.n), np.diff(np.r_[starts, self.rows]))
        self.from_sq = np.round(cols["from_pos"] * 14)

    def pick(self, score):
        """Row index of the highest-scoring move in each decision (ties: most advanced piece)."""
        s = score + 1e-6 * self.from_sq
        gmax = np.maximum.reduceat(s, self.starts)
        hit = np.flatnonzero(s >= gmax[self.group])
        first = np.r_[True, self.group[hit][1:] != self.group[hit][:-1]]
        return hit[first]

    def avg_loss(self, score):
        return self.c["loss"][self.pick(score)].mean()

    def report(self, label, score):
        rows = self.pick(score)
        loss = self.c["loss"][rows]
        print(f"  {label:<44} avg loss {loss.mean():.4f}  best {100 * (loss <= 1e-7).mean():5.1f}%  "
              f"accuracy {100 * np.exp(-loss.mean() / 0.4):5.1f}")


def rule_stats(d):
    print("\n2. Simple rules, on decisions where the rule actually discriminates")
    print(f"  {'rule':<16} {'applies':>8} {'best has it':>12} {'loss if follow':>15} {'loss if avoid':>14}")
    loss = d.c["loss"]
    for name in BINARY:
        f = d.c[name] > 0.5
        has = np.add.reduceat(f.astype(int), d.starts)
        size = np.diff(np.r_[d.starts, d.rows])
        varies = (has > 0) & (has < size)
        if not varies.any():
            continue
        g = varies[d.group]
        # Best achievable loss among moves with / without the feature, per decision.
        big = 1e9
        with_f = np.minimum.reduceat(np.where(f, loss, big), d.starts)[varies]
        without = np.minimum.reduceat(np.where(~f, loss, big), d.starts)[varies]
        print(f"  {name:<16} {100 * varies.mean():7.1f}% {100 * (with_f <= without).mean():11.1f}% "
              f"{with_f.mean():15.3f} {without.mean():14.3f}")
    print("  ('loss if follow' = loss of the best move that follows the rule; lower is better)")


def fit_points(d, names, features, grids, start):
    X = np.stack([d.c[f] for f in features], axis=1)
    w = np.array(start, dtype=float)
    best = d.avg_loss(X @ w)
    for sweep in range(6):
        improved = False
        for k, f in enumerate(features):
            for v in grids[k]:
                if v == w[k]:
                    continue
                trial = w.copy()
                trial[k] = v
                loss = d.avg_loss(X @ trial)
                if loss < best - 1e-6:
                    best, w, improved = loss, trial, True
        print(f"  sweep {sweep + 1}: avg loss {best:.4f}  weights " +
              ", ".join(f"{f}={v:g}" for f, v in zip(features, w)))
        if not improved:
            break
    return w, best


def main(path):
    names, cols, starts = load(path)
    d = Decisions(cols, starts)
    print(f"{d.n} decisions, {d.rows} candidate moves ({d.rows / d.n:.2f} per decision)")

    print("\n1. Baselines")
    rng = np.random.default_rng(0)
    d.report("random move", rng.random(d.rows))
    d.report("most advanced piece", np.zeros(d.rows))
    d.report("least advanced piece", -d.c["from_pos"])
    d.report("capture > rosette > bear off > advance", 300 * d.c["capture"] + 200 * d.c["rosette"]
             + 100 * d.c["bear_off"])

    rule_stats(d)

    print("\n3. Fitted point system (coordinate descent on average loss)")
    features = ["capture", "rosette", "central", "leave_central", "enter", "bear_off",
                "to_end_lane", "enters_shared", "risk_from", "risk_to", "exposure", "pressure"]
    ints = list(range(-10, 11))
    grids = [ints] * 8 + [list(range(-20, 21))] * 4  # risk features: points per 100% risk / 10
    start = [3, 3, 1, -1, 1, 1, 1, 0, 0, 0, 0, 0]
    w, best = fit_points(d, names, features, grids, start)
    full = dict(zip(features, w))
    print("\n  weights in `ur heval` order:")
    order = names[4:]
    print("  " + ",".join(f"{full.get(n, 0):g}" for n in order))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
