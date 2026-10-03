#include <cmath>

#include "certify.h"
#include "index.h"
#include "solver.h"
#include "test_framework.h"

using namespace ur;

// Interval iteration on classes <= 2: bounds must contain the value-iteration solution
// (which matches an exact rational solve), be tight, and certify every decision with
// the same move value iteration picks.
TEST(certifier_brackets_values_and_certifies_small_classes) {
    Indexer ix;
    for (int threads : {1, 4}) {
        Certifier cert(ix);
        cert.setThreads(threads);
        cert.setMinParallelSize(0);
        Solver solver(ix);
        for (auto [x, y] : {std::pair<int, int>{1, 1}, {1, 2}, {2, 2}}) {
            Certifier::PairStats st = cert.solvePair(x, y, 1e-12, false);
            CHECK(st.maxGap < 1e-12);
            solver.solvePair(x, y, 1e-14, false);
        }
        long outside = 0, decisions = 0, certified = 0, differ = 0;
        for (auto [x, y] : {std::pair<int, int>{1, 1}, {1, 2}, {2, 1}, {2, 2}}) {
            std::vector<uint16_t> policy;
            Certifier::ClassCheck c = cert.certifyClass(x, y, policy, nullptr);
            decisions += c.decisions;
            certified += c.certified;
            ix.forEach(x, y, [&](uint32_t i, const State& s) {
                double v = solver.value(s);
                Certifier::Bounds b = cert.bounds(s);
                outside += v < b.lo - 1e-13 || v > b.hi + 1e-13;
                for (int roll = 1; roll <= kMaxRoll; ++roll) {
                    int k = solver.bestMove(s, roll);
                    uint16_t expect = k < 0 ? kNoMove : uint16_t(legalMoves(s, roll)[k].from);
                    differ += (policy[i] >> (4 * (roll - 1)) & 0xF) != expect;
                }
            });
        }
        CHECK_EQ(outside, 0L);
        CHECK(decisions > 0);
        CHECK_EQ(certified, decisions);
        CHECK_EQ(differ, 0L);
        State start;
        start.waiting = {1, 1};
        Certifier::Bounds b = cert.bounds(start);
        CHECK(b.lo <= 0.530049839525 + 1e-12 && 0.530049839525 - 1e-12 <= b.hi);
    }
}
