#include "sim.h"

namespace ur {

const char* policyName(Policy p) {
    switch (p) {
        case Policy::Optimal: return "optimal";
        case Policy::Random: return "random";
        case Policy::Greedy: return "greedy";
    }
    return "?";
}

int choose(Policy p, const Solver& solver, const State& s, int roll, const MoveList& list,
           std::mt19937_64& rng) {
    switch (p) {
        case Policy::Optimal: return solver.bestMove(s, roll);
        case Policy::Random: return int(rng() % uint64_t(list.size));
        case Policy::Greedy: {
            // A plausible human heuristic: capture, else rosette, else bear off, else
            // advance the most advanced piece.
            int best = 0, bestScore = -1;
            for (int i = 0; i < list.size; ++i) {
                const Move& m = list[i];
                int score = m.capture ? 300 : m.extraTurn ? 200 : m.to == kExit ? 100 : m.from;
                if (score > bestScore) {
                    bestScore = score;
                    best = i;
                }
            }
            return best;
        }
    }
    return 0;
}

bool playOut(State s, Policy first, Policy second, const Solver& solver, std::mt19937_64& rng) {
    std::discrete_distribution<int> dice(kRollWeight.begin(), kRollWeight.end());
    bool firstToMove = true;
    while (!s.gameOver()) {
        int roll = dice(rng);
        MoveList list = legalMoves(s, roll);
        if (list.empty()) {
            s = pass(s);
            firstToMove = !firstToMove;
            continue;
        }
        const Move& m = list[choose(firstToMove ? first : second, solver, s, roll, list, rng)];
        s = apply(s, m);
        if (!m.extraTurn) firstToMove = !firstToMove;
    }
    // The player to move in a finished game has lost.
    return !firstToMove;
}

}  // namespace ur
