#include <cmath>

#include "index.h"
#include "solver.h"
#include "test_framework.h"

using namespace ur;

// Solves every class with x, y <= 2 in memory (serial and threaded) and checks the
// result against values confirmed by tools/verify_small.py (exact for (1,1)).
TEST(solver_small_classes_match_verified_values) {
    Indexer ix;
    for (int threads : {1, 4}) {
        Solver solver(ix);
        solver.setThreads(threads);
        solver.setMinParallelSize(0);  // exercise the threaded path on tiny classes
        for (auto [x, y] : {std::pair<int, int>{1, 1}, {1, 2}, {2, 2}})
            solver.solvePair(x, y, 1e-13, false);

        State start;
        start.waiting = {1, 1};
        CHECK(std::fabs(solver.value(start) - 0.530049839525) < 1e-11);
        start.waiting = {2, 2};
        CHECK(std::fabs(solver.value(start) - 0.518572907496) < 1e-11);
        start.waiting = {1, 2};
        CHECK(std::fabs(solver.value(start) - 0.777976461169) < 1e-11);

        double worst = 0;
        for (auto [x, y] : {std::pair<int, int>{1, 1}, {1, 2}, {2, 1}, {2, 2}})
            ix.forEach(x, y, [&](uint32_t, const State& s) {
                worst = std::max(worst, std::fabs(solver.bellman(s) - solver.value(s)));
            });
        CHECK(worst < 1e-12);
    }
}

TEST(best_move_is_argmax_of_move_values) {
    Indexer ix;
    Solver solver(ix);
    solver.solvePair(1, 1, 1e-13, false);
    solver.solvePair(1, 2, 1e-13, false);
    solver.solvePair(2, 2, 1e-13, false);
    long bad = 0;
    ix.forEach(2, 2, [&](uint32_t, const State& s) {
        for (int roll = 1; roll <= kMaxRoll; ++roll) {
            MoveList list = legalMoves(s, roll);
            int b = solver.bestMove(s, roll);
            if (list.empty()) {
                bad += b != -1;
                continue;
            }
            for (const Move& m : list)
                bad += solver.moveValue(s, m) > solver.moveValue(s, list[b]);
        }
    });
    CHECK_EQ(bad, 0L);
}
