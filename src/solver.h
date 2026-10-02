#pragma once

// Value iteration over pairs of classes {(x, y), (y, x)}.
//
// V(s) is the probability that the player to move in s wins, before they roll:
//   V(s) = sum_r p(r) * best_r(s)
//   best_r(s) = max over legal moves m of moveValue(s, m), or 1 - V(flip(s)) if none
//   moveValue = V(s')      if m lands on a rosette (same player moves again)
//             = 1          if m bears off the mover's last piece
//             = 1 - V(s')  otherwise (s' is seen by the opponent)
// A pair only reaches itself and pairs with one fewer unscored piece, so pairs are
// solved in increasing order of x + y.

#include <cstdint>
#include <string>
#include <vector>

#include "index.h"
#include "ur.h"

namespace ur {

class Solver {
public:
    explicit Solver(const Indexer& ix);

    const Indexer& indexer() const { return ix_; }

    bool hasClass(int x, int y) const { return !values_[x][y].empty(); }
    std::vector<double>& values(int x, int y) { return values_[x][y]; }
    const std::vector<double>& values(int x, int y) const { return values_[x][y]; }

    // V(s); s's class must be loaded. Values are read and written with relaxed atomics
    // (plain loads and stores on arm64/x86-64) so parallel sweeps are well-defined.
    double value(const State& s) const {
        return loadValue(values_[unscored(s, 0)][unscored(s, 1)][ix_.index(s)]);
    }
    // Win probability for the player making move m in s.
    double moveValue(const State& s, const Move& m) const;
    // Right-hand side of the Bellman equation for s.
    double bellman(const State& s) const;
    // The best move for s and roll (index into legalMoves(s, roll)), or -1 if none.
    int bestMove(const State& s, int roll) const;

    // Worker threads for sweeps of large classes (1 = serial, exact Gauss-Seidel order).
    void setThreads(int n) { threads_ = n < 1 ? 1 : n; }
    // Classes smaller than this always sweep serially (threads cost more than they save).
    void setMinParallelSize(uint32_t n) { minParallelSize_ = n; }

    struct Stats {
        int sweeps = 0;
        double seconds = 0;
        double lastDelta = 0;
    };
    // Solves {(x, y), (y, x)} until a full sweep changes no value by more than tol.
    // Lower pairs must already be loaded. Progress goes to stderr if verbose.
    Stats solvePair(int x, int y, double tol, bool verbose);

    // On-disk format: 32-byte header (magic, version, x, y, count) then doubles.
    bool load(const std::string& dir, int x, int y);
    void save(const std::string& dir, int x, int y) const;

private:
    static double loadValue(const double& d) {
        double out;
        __atomic_load(&d, &out, __ATOMIC_RELAXED);
        return out;
    }
    static void storeValue(double& d, double v) { __atomic_store(&d, &v, __ATOMIC_RELAXED); }

    double sweep(int x, int y);
    double sweepCodes(int x, int y, int codeBegin, int codeEnd);

    int threads_ = 1;
    uint32_t minParallelSize_ = 200000;
    const Indexer& ix_;
    std::vector<std::vector<std::vector<double>>> values_;
};

std::string classFile(const std::string& dir, int x, int y);

}  // namespace ur
