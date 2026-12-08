#pragma once

// Certified optimal policy via interval iteration.
//
// For every state we keep bounds lo(s) <= V*(s) <= hi(s), starting from [0, 1], and
// repeatedly apply the Bellman update to the bounds:
//   moveBounds = [lo(s'), hi(s')]          extra turn (same player moves next)
//              = [1, 1]                    bearing off the last piece
//              = [1 - hi(s'), 1 - lo(s')]  otherwise (opponent moves next)
//   pass       = [1 - hi(flip s), 1 - lo(flip s)]
//   lo'(s) = sum_r p(r) max_m moveBounds.lo - kSlack,  hi'(s) = ... .hi + kSlack
// V* is the unique fixed point of the Bellman equation (the game ends with probability
// 1 under all strategies; see docs/RESULTS.md), the update is monotone, so if the bounds
// contain V* before an update they contain it after, whatever order states are
// updated in and whatever (old or new) neighbour bounds a parallel sweep reads.
// kSlack covers floating-point rounding: one update is ~10 IEEE operations on values
// of magnitude <= 16, total rounding error < 1e-15, and kSlack is 10x that.
//
// A decision (state, roll) is certified when the best move's lower bound exceeds every
// other move's upper bound: then that move is strictly optimal for V* itself.

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "index.h"
#include "ur.h"

namespace ur {

constexpr double kSlack = 1e-14;

// Policy files: data/policy_X_Y.bin, 32-byte header ("URP1", version, x, y, count),
// then one uint16 per state in index order. Bits 4(r-1)..4(r-1)+3 hold the from-square
// (0 = enter a piece) of the certified best move for roll r = 1..4, or 0xF if no
// legal move exists. A roll of 0 always passes.
constexpr uint16_t kNoMove = 0xF;
std::string policyFile(const std::string& dir, int x, int y);

class Certifier {
public:
    explicit Certifier(const Indexer& ix);
    void setThreads(int n) { threads_ = n < 1 ? 1 : n; }
    void setMinParallelSize(uint32_t n) { minParallelSize_ = n; }

    struct Bounds {
        double lo, hi;
    };
    Bounds bounds(const State& s) const;
    Bounds moveBounds(const State& s, const Move& m) const;

    struct PairStats {
        int sweeps = 0;
        double seconds = 0;
        double maxGap = 0;  // largest hi - lo over the pair at the end
    };
    // Tightens the bounds of {(x, y), (y, x)} until the largest gap is below targetGap
    // or stops improving. Lower pairs must already be done.
    PairStats solvePair(int x, int y, double targetGap, bool verbose);

    struct ClassCheck {
        long decisions = 0;      // states x rolls with >= 2 legal moves
        long certified = 0;
        double minMargin = 1;    // smallest best.lo - max(other.hi) among decisions
        double maxGap = 0;
    };
    // Certifies every decision of class (x, y); fills policy (one entry per state).
    // Uncertified decisions are written to log (if non-null) and get the move with the
    // best midpoint in the policy.
    ClassCheck certifyClass(int x, int y, std::vector<uint16_t>& policy, std::FILE* log) const;

    const std::vector<double>& lo(int x, int y) const { return lo_[x][y]; }
    const std::vector<double>& hi(int x, int y) const { return hi_[x][y]; }

private:
    static double loadValue(const double& d) {
        double out;
        __atomic_load(&d, &out, __ATOMIC_RELAXED);
        return out;
    }
    static void storeValue(double& d, double v) { __atomic_store(&d, &v, __ATOMIC_RELAXED); }

    double sweep(int x, int y);
    double sweepCodes(int x, int y, int codeBegin, int codeEnd);

    const Indexer& ix_;
    int threads_ = 1;
    uint32_t minParallelSize_ = 200000;
    std::vector<std::vector<std::vector<double>>> lo_, hi_;
};

void savePolicy(const std::string& dir, int x, int y, const std::vector<uint16_t>& policy);
bool loadPolicy(const std::string& dir, int x, int y, uint32_t count, std::vector<uint16_t>& policy);

}  // namespace ur
