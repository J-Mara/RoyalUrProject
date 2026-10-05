#pragma once

// Monte Carlo play, for checking solved values against actual outcomes.

#include <cstdint>
#include <random>

#include "solver.h"
#include "ur.h"

namespace ur {

enum class Policy { Optimal, Random, Greedy };

const char* policyName(Policy p);

// Index into legalMoves(s, roll) chosen by the policy (list must be non-empty).
int choose(Policy p, const Solver& solver, const State& s, int roll, const MoveList& list,
           std::mt19937_64& rng);

// Softmax bot (as in the practice UI): picks move i with probability proportional to
// exp(-loss_i / t), loss in percentage points of win probability; t <= 0 = best move.
int chooseSoftmax(const Solver& solver, const State& s, const MoveList& list, double t,
                  std::mt19937_64& rng);

// Plays from s (player to move = "first") to the end. Returns true if first wins.
bool playOut(State s, Policy first, Policy second, const Solver& solver, std::mt19937_64& rng);

}  // namespace ur
