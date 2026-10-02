#include <sys/stat.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#include "index.h"
#include "solver.h"
#include "ur.h"

using namespace ur;

namespace {

const std::string kDataDir = "data";

void usage() {
    std::cerr << "usage:\n"
                 "  ur solve [N=7] [tol=1e-13]  solve every class with x, y <= N, in order;\n"
                 "                              pairs already saved in data/ are loaded\n"
                 "  ur check [N=7]              Bellman residual and value range over all\n"
                 "                              solved classes with x, y <= N\n"
                 "  ur dump X Y                 print every state of class (X, Y) with its value\n";
}

// All pieces waiting: the start of an x-vs-y piece game.
State startOf(int x, int y) {
    State s;
    s.waiting = {uint8_t(x), uint8_t(y)};
    return s;
}

// Calls fn(x, y) for each pair {(x, y), (y, x)} with x <= y <= n, lower pairs first.
template <typename Fn>
void forEachPair(int n, Fn&& fn) {
    for (int sum = 2; sum <= 2 * n; ++sum)
        for (int x = 1; x <= n; ++x) {
            int y = sum - x;
            if (y >= x && y <= n) fn(x, y);
        }
}

bool loadPair(Solver& solver, int x, int y) {
    return solver.load(kDataDir, x, y) && solver.load(kDataDir, y, x);
}

int solve(int n, double tol) {
    mkdir(kDataDir.c_str(), 0755);
    Indexer ix;
    Solver solver(ix);
    std::printf("%-8s %12s %7s %10s %10s  %s\n", "pair", "states", "sweeps", "seconds",
                "delta", "V(start)");
    forEachPair(n, [&](int x, int y) {
        uint64_t states = ix.classSize(x, y) + (x == y ? 0 : ix.classSize(y, x));
        if (loadPair(solver, x, y)) {
            std::printf("(%d,%d)    %12llu  loaded from %s\n", x, y, (unsigned long long)states,
                        kDataDir.c_str());
            std::fflush(stdout);
            return;
        }
        Solver::Stats st = solver.solvePair(x, y, tol, true);
        solver.save(kDataDir, x, y);
        if (x != y) solver.save(kDataDir, y, x);
        std::printf("(%d,%d)    %12llu %7d %10.2f %10.2e  %.12f", x, y,
                    (unsigned long long)states, st.sweeps, st.seconds, st.lastDelta,
                    solver.value(startOf(x, y)));
        if (x != y) std::printf("  (%d,%d): %.12f", y, x, solver.value(startOf(y, x)));
        std::printf("\n");
        std::fflush(stdout);
    });
    return 0;
}

int check(int n) {
    Indexer ix;
    Solver solver(ix);
    bool ok = true;
    forEachPair(n, [&](int x, int y) {
        if (!loadPair(solver, x, y)) {
            std::printf("(%d,%d) not solved yet\n", x, y);
            ok = false;
        }
    });
    if (!ok) return 1;
    double worst = 0, lo = 1, hi = 0;
    for (int x = 1; x <= n; ++x)
        for (int y = 1; y <= n; ++y) {
            const auto& v = solver.values(x, y);
            double classWorst = 0;
            ix.forEach(x, y, [&](uint32_t i, const State& s) {
                classWorst = std::max(classWorst, std::fabs(solver.bellman(s) - v[i]));
                lo = std::min(lo, v[i]);
                hi = std::max(hi, v[i]);
            });
            worst = std::max(worst, classWorst);
            std::printf("(%d,%d) max Bellman residual %.3e\n", x, y, classWorst);
        }
    std::printf("overall max residual %.3e, values in [%.6f, %.6f]\n", worst, lo, hi);
    for (int k = 1; k <= n; ++k)
        std::printf("V(start of %d-piece game) = %.12f\n", k, solver.value(startOf(k, k)));
    return lo >= 0 && hi <= 1 ? 0 : 1;
}

// One line per state of class (x, y): my board, their board (14-bit masks, bit sq-1),
// my waiting, their waiting, value. For checking with independent tools.
int dump(int x, int y) {
    Indexer ix;
    Solver solver(ix);
    if (!solver.load(kDataDir, x, y)) {
        std::fprintf(stderr, "(%d,%d) not solved yet\n", x, y);
        return 1;
    }
    const auto& v = solver.values(x, y);
    ix.forEach(x, y, [&](uint32_t i, const State& s) {
        std::printf("%d %d %d %d %.17g\n", s.board[0], s.board[1], s.waiting[0], s.waiting[1],
                    v[i]);
    });
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        usage();
        return 2;
    }
    std::string cmd = argv[1];
    int n = argc > 2 ? std::atoi(argv[2]) : kPieces;
    if (n < 1 || n > kPieces) {
        usage();
        return 2;
    }
    if (cmd == "solve") return solve(n, argc > 3 ? std::atof(argv[3]) : 1e-13);
    if (cmd == "check") return check(n);
    if (cmd == "dump" && argc == 4) return dump(n, std::atoi(argv[3]));
    usage();
    return 2;
}
