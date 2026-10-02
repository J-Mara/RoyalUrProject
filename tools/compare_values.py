#!/usr/bin/env python3
"""Compare value files of the same classes in two data directories.

usage: python3 tools/compare_values.py DIR_A DIR_B
Prints the max absolute difference for every class present in both.
"""

import glob
import os
import sys

import numpy as np

HEADER = 32


def read(path):
    with open(path, "rb") as f:
        head = f.read(HEADER)
        assert head[:4] == b"URV1", path
        return np.frombuffer(f.read(), dtype=np.float64)


def main(a, b):
    worst = 0.0
    names = sorted(os.path.basename(p) for p in glob.glob(os.path.join(a, "values_*.bin")))
    shared = [n for n in names if os.path.exists(os.path.join(b, n))]
    for name in shared:
        va, vb = read(os.path.join(a, name)), read(os.path.join(b, name))
        if va.shape != vb.shape:
            print(f"{name}: size mismatch {va.shape} vs {vb.shape}")
            return 1
        d = float(np.max(np.abs(va - vb)))
        worst = max(worst, d)
        print(f"{name}: {va.size:>10} values, max |diff| = {d:.3e}")
    print(f"{len(shared)} classes compared, overall max |diff| = {worst:.3e}")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:3]))
