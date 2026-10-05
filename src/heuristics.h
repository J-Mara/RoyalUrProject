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

// A heuristic is a list of weighted terms; a term is one feature or the product of two.
struct HeuristicTerm {
    double weight;
    int a, b;  // feature indices; b = -1 for a single feature
};
using Heuristic = std::vector<HeuristicTerm>;

// Plain weights, one per feature (in Feature order).
Heuristic heuristicFromWeights(const std::vector<double>& weights);
// Model file: one term per line, "weight feature" or "weight feature*feature";
// blank lines and lines starting with # are ignored. Returns false on errors.
bool loadHeuristic(const std::string& path, Heuristic& h, std::string& error);

// A point-system player: plays the legal move with the highest total of its terms
// (ties go to the move from the most advanced square). Plays `games` games against
// the optimal player (seats alternate) and prints its average loss per decision,
// best-move rate, accuracy and win rate.
int evaluateHeuristic(const Solver& solver, long games, const Heuristic& h);

}  // namespace ur
