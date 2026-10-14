#pragma once

// Tools for finding teachable heuristics (see tools/heuristics.py).

#include <string>
#include <vector>

#include "solver.h"

namespace ur {

// Plays `games` games between two softmax bots of temperature t and writes every
// decision (>= 2 legal moves, either side) to path as float32 rows:
//   decision id, loss (pts), roll, number of moves, features (kNumFeatures)
// Feature names go to path + ".names", one per line. The solver must hold all classes.
int writeDataset(const Solver& solver, long games, double t, const std::string& path);

// A heuristic is a list of weighted terms. A term is a product of features, optionally
// restricted to moves from / to a given square (from=0 means entering, to=15 bearing off).
struct HeuristicTerm {
    double weight;
    std::vector<int> features;  // indices into Features; empty = constant 1
    int fromEq = -1, toEq = -1;
};
using Heuristic = std::vector<HeuristicTerm>;

// Plain weights, one per feature (in Feature order).
Heuristic heuristicFromWeights(const std::vector<double>& weights);
// Model file: one term per line, "weight part*part*...", each part a feature name,
// from=K or to=K (e.g. "3 capture", "-2 leave_central*my_waiting", "4 to=8").
// Blank lines and lines starting with # are ignored. Returns false on errors.
bool loadHeuristic(const std::string& path, Heuristic& h, std::string& error);

// One applicable term of a heuristic for a specific move: a readable label (e.g.
// "land on 8", "leave 8, risk 4/16 where you land") and the points it contributes.
struct ScorePart {
    std::string label;
    double points;
};
// Total score of move m in s and the non-zero terms that make it up.
double explainMove(const Heuristic& h, const State& s, const Move& m, std::vector<ScorePart>& parts);

// A point-system player: plays the legal move with the highest total of its terms
// (ties go to the move from the most advanced square). Plays `games` games against
// the optimal player (seats alternate) and prints its average loss per decision,
// best-move rate, accuracy and win rate.
int evaluateHeuristic(const Solver& solver, long games, const Heuristic& h);

}  // namespace ur
