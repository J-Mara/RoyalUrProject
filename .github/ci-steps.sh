#!/bin/bash
# The checks CI runs (also runnable locally: CXX=g++ ./.github/ci-steps.sh).
set -euxo pipefail
make CXX="$CXX" CXXFLAGS="-std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -MMD -MP -pthread"
make test CXX="$CXX"
# Solve and check every game with up to 3 pieces per side.
./build/ur solve 3 1e-13 2
./build/ur check 3
./build/ur sim 3 20000
# An independent Python implementation must agree on the smallest classes.
python3 -m pip install -r tools/requirements.txt
python3 tools/verify_small.py
