#include <sys/stat.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "certify.h"
#include "features.h"
#include "heuristics.h"
#include "index.h"
#include "rgu.h"
#include "server.h"
#include "sim.h"
#include "solver.h"
#include "ur.h"

using namespace ur;

namespace {

// Value files live in data/ unless UR_DATA names another directory.
const std::string kDataDir = std::getenv("UR_DATA") ? std::getenv("UR_DATA") : "data";

void usage() {
    std::cerr << "usage:\n"
                 "  ur solve [N=7] [tol=1e-13] [threads=all cores]\n"
                 "                              solve every class with x, y <= N, in order;\n"
                 "                              pairs already saved in data/ are loaded\n"
                 "  ur check [N=7]              Bellman residual and value range over all\n"
                 "                              solved classes with x, y <= N\n"
                 "  ur sim [N=7] [games=100000] [seed=1]\n"
                 "                              Monte Carlo checks of the solved N-piece game\n"
                 "  ur query MINE THEIRS MW TW  move values in a position, e.g. ur query 1,6 5,8 4 5\n"
                 "                              (squares 1..14 or -, then waiting counts)\n"
                 "  ur stats [N=7]              how close best and second-best moves are, greedy agreement\n"
                 "  ur dataset GAMES T FILE     decisions from softmax-T self-play, with move features\n"
                 "  ur heval GAMES MODEL        heuristic vs optimal; MODEL = model file or w1,...,wF\n"
                 "  ur certify [threads] [gap=1e-12]\n"
                 "                              interval iteration: certify every decision, write\n"
                 "                              data/policy_X_Y.bin, bound the error of data/values\n"
                 "  ur policycheck              policy files vs the value-iteration argmax\n"
                 "  ur calibrate [games=20000] [T,T,...]\n"
                 "                              loss/best-move/win stats of softmax bots vs optimal\n"
                 "  ur serve [port=8765]        practice UI at http://localhost:PORT (run from repo root)\n"
                 "  ur import-rgu FILE DIR       convert a RoyalUr.net f64 Finkel table into value files in DIR\n"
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

int solve(int n, double tol, int threads) {
    mkdir(kDataDir.c_str(), 0755);
    Indexer ix;
    Solver solver(ix);
    solver.setThreads(threads);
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

// Simulation checks on the solved N-piece game:
//  1. optimal self-play from the start; win rate vs V(start)
//  2. optimal self-play from random states of all classes <= N; z-scores vs V
//  3. win rates of optimal against simple strategies
int sim(int n, long games, uint64_t seed) {
    Indexer ix;
    Solver solver(ix);
    bool ok = true;
    forEachPair(n, [&](int x, int y) { ok = ok && loadPair(solver, x, y); });
    if (!ok) {
        std::fprintf(stderr, "classes up to %d not all solved\n", n);
        return 1;
    }
    std::mt19937_64 rng(seed);
    auto zscore = [](double wins, double games, double p) {
        return (wins / games - p) / std::sqrt(p * (1 - p) / games);
    };

    State start = startOf(n, n);
    double v = solver.value(start);
    long wins = 0;
    for (long g = 0; g < games; ++g)
        wins += playOut(start, Policy::Optimal, Policy::Optimal, solver, rng);
    std::printf("self-play from start: %ld/%ld = %.5f, V = %.5f, z = %+.2f\n", wins, games,
                double(wins) / games, v, zscore(wins, games, v));

    const int kStates = 200;
    long perState = std::max(1L, games / kStates);
    double sumZ2 = 0, maxZ = 0;
    for (int k = 0; k < kStates; ++k) {
        int x = 1 + int(rng() % uint64_t(n)), y = 1 + int(rng() % uint64_t(n));
        State s = ix.state(x, y, uint32_t(rng() % ix.classSize(x, y)));
        double p = solver.value(s);
        long w = 0;
        for (long g = 0; g < perState; ++g)
            w += playOut(s, Policy::Optimal, Policy::Optimal, solver, rng);
        if (p > 1e-9 && p < 1 - 1e-9) {
            double z = zscore(w, perState, p);
            sumZ2 += z * z;
            maxZ = std::max(maxZ, std::fabs(z));
        }
    }
    std::printf("self-play from %d random states x %ld games: mean z^2 = %.3f (expect ~1), "
                "max |z| = %.2f\n", kStates, perState, sumZ2 / kStates, maxZ);

    const Policy kOthers[] = {Policy::Random, Policy::Greedy};
    for (Policy other : kOthers) {
        for (bool optimalFirst : {true, false}) {
            Policy a = optimalFirst ? Policy::Optimal : other;
            Policy b = optimalFirst ? other : Policy::Optimal;
            long w = 0;
            for (long g = 0; g < games; ++g) w += playOut(start, a, b, solver, rng);
            double optimalRate = optimalFirst ? double(w) / games : 1 - double(w) / games;
            std::printf("optimal (%s) vs %s: optimal wins %.4f\n",
                        optimalFirst ? "first" : "second", policyName(other), optimalRate);
        }
    }
    long w = 0;
    for (long g = 0; g < games; ++g) w += playOut(start, Policy::Greedy, Policy::Greedy, solver, rng);
    std::printf("greedy vs greedy: first player wins %.4f\n", double(w) / games);
    return 0;
}

// Over every decision (state and roll with at least two legal moves) in classes <= N:
// how close the best and second-best moves are, and how often greedy picks a best move.
int stats(int n) {
    Indexer ix;
    Solver solver(ix);
    bool ok = true;
    forEachPair(n, [&](int x, int y) { ok = ok && loadPair(solver, x, y); });
    if (!ok) {
        std::fprintf(stderr, "classes up to %d not all solved\n", n);
        return 1;
    }
    const double kEdges[] = {0, 1e-12, 1e-10, 1e-8, 1e-6, 1e-4, 1e-2};
    const int kBuckets = sizeof kEdges / sizeof kEdges[0];
    long gapCount[kBuckets + 1] = {}, decisions = 0, forced = 0, greedyAgrees = 0;
    std::mt19937_64 rng(0);
    for (int x = 1; x <= n; ++x)
        for (int y = 1; y <= n; ++y)
            ix.forEach(x, y, [&](uint32_t, const State& s) {
                for (int roll = 1; roll <= kMaxRoll; ++roll) {
                    MoveList list = legalMoves(s, roll);
                    if (list.size < 2) {
                        forced += list.size;
                        continue;
                    }
                    ++decisions;
                    double v[kPieces], best = -1, second = -1;
                    for (int i = 0; i < list.size; ++i) {
                        v[i] = solver.moveValue(s, list[i]);
                        if (v[i] > best) {
                            second = best;
                            best = v[i];
                        } else if (v[i] > second) {
                            second = v[i];
                        }
                    }
                    double gap = best - second;
                    if (gap <= 1e-10) {
                        std::printf("near tie (gap %.2e): ur query %s %s %d %d, roll %d\n", gap,
                                    formatSquares(s.board[0]).c_str(), formatSquares(s.board[1]).c_str(),
                                    s.waiting[0], s.waiting[1], roll);
                    }
                    int b = 0;
                    while (b < kBuckets && gap > kEdges[b]) ++b;
                    ++gapCount[b];
                    int g = choose(Policy::Greedy, solver, s, roll, list, rng);
                    greedyAgrees += v[g] >= best - 1e-12;
                }
            });
    std::printf("classes x, y <= %d: %ld decisions with >= 2 moves, %ld forced single moves\n",
                n, decisions, forced);
    std::printf("gap between best and second-best move:\n");
    for (int b = 0; b <= kBuckets; ++b) {
        if (b == 0) std::printf("  exactly 0       ");
        else if (b < kBuckets) std::printf("  (%.0e, %.0e] ", kEdges[b - 1], kEdges[b]);
        else std::printf("  > %.0e         ", kEdges[kBuckets - 1]);
        std::printf("%12ld  %7.4f%%\n", gapCount[b], 100.0 * gapCount[b] / decisions);
    }
    std::printf("greedy picks a best move in %.2f%% of decisions\n",
                100.0 * greedyAgrees / decisions);
    return 0;
}

// Shows V and every move's win probability for each roll in one position.
int query(char** argv) {
    State s;
    int myWaiting = std::atoi(argv[4]), theirWaiting = std::atoi(argv[5]);
    if (!parseSquares(argv[2], s.board[0]) || !parseSquares(argv[3], s.board[1]) ||
        myWaiting < 0 || theirWaiting < 0) {
        std::fprintf(stderr, "bad position\n");
        return 2;
    }
    s.waiting = {uint8_t(myWaiting), uint8_t(theirWaiting)};
    int x = unscored(s, 0), y = unscored(s, 1);
    if (x < 1 || x > kPieces || y < 1 || y > kPieces || (s.board[0] & s.board[1] & 0x0FF0)) {
        std::fprintf(stderr, "not a valid non-terminal position\n");
        return 2;
    }
    Indexer ix;
    Solver solver(ix);
    // Successors can reach (x, y), (y, x), (y, x-1) and (x, y-1).
    for (auto [a, b] : {std::pair<int, int>{x, y}, {y, x}, {y, x - 1}, {x, y - 1}})
        if (a >= 1 && b >= 1 && !solver.hasClass(a, b) && !solver.load(kDataDir, a, b)) {
            std::fprintf(stderr, "class (%d,%d) not solved yet\n", a, b);
            return 1;
        }
    std::printf("%s", render(s).c_str());
    std::printf("class (%d,%d), index %u, P(X wins) = %.9f\n", x, y, ix.index(s),
                solver.value(s));
    for (int roll = 1; roll <= kMaxRoll; ++roll) {
        MoveList list = legalMoves(s, roll);
        std::printf("roll %d (p=%2d/16):", roll, kRollWeight[roll]);
        if (list.empty()) {
            std::printf(" no legal move, pass\n");
            continue;
        }
        double best = 0;
        for (const Move& m : list) best = std::max(best, solver.moveValue(s, m));
        for (const Move& m : list) {
            double v = solver.moveValue(s, m);
            std::printf("  %s%d->%s%s%s %.6f", v >= best - 1e-12 ? "*" : "", m.from,
                        m.to == kExit ? "off" : std::to_string(m.to).c_str(),
                        m.capture ? "x" : "", m.extraTurn ? "+" : "", v);
        }
        std::printf("\n");
    }
    std::printf("(* best within 1e-12, x capture, + extra turn; values are P(X wins))\n");
    return 0;
}

// Plays several strategies against the optimal player and reports, for the tested
// strategy: average loss per real decision (percentage points of win probability),
// best-move rate, and win rate. Used to calibrate the UI's accuracy score and bot levels
// (softmax levels match web/app.js: P(move) ~ exp(-loss_pts / T)).
int calibrate(long games, const std::string& temps) {
    Indexer ix;
    Solver solver(ix);
    bool ok = true;
    forEachPair(kPieces, [&](int x, int y) { ok = ok && loadPair(solver, x, y); });
    if (!ok) {
        std::fprintf(stderr, "the full game must be solved first\n");
        return 1;
    }
    std::mt19937_64 rng(5);
    std::discrete_distribution<int> dice(kRollWeight.begin(), kRollWeight.end());
    struct Level { std::string name; double t; };  // t == -1: random, t == -2: greedy
    std::vector<Level> levels;
    std::istringstream in(temps);
    for (std::string tok; std::getline(in, tok, ',');) levels.push_back({"T=" + tok, std::atof(tok.c_str())});
    levels.push_back({"greedy", -2});
    levels.push_back({"random", -1});
    std::printf("%-18s %10s %10s %12s %10s\n", "strategy", "avg loss", "best %", "vs optimal",
                "decisions");
    for (const Level& lv : levels) {
        double lossSum = 0;
        long decisions = 0, best = 0, wins = 0;
        for (long g = 0; g < games; ++g) {
            State s;
            bool testedToMove = g % 2 == 0;  // alternate seats
            while (!s.gameOver()) {
                int roll = dice(rng);
                MoveList list = legalMoves(s, roll);
                if (list.empty()) {
                    s = pass(s);
                    testedToMove = !testedToMove;
                    continue;
                }
                int pick;
                if (!testedToMove) {
                    pick = solver.bestMove(s, roll);
                } else {
                    double v[kPieces], top = 0;
                    for (int i = 0; i < list.size; ++i) top = std::max(top, v[i] = solver.moveValue(s, list[i]));
                    if (lv.t == -1) {
                        pick = int(rng() % uint64_t(list.size));
                    } else if (lv.t == -2) {
                        pick = choose(Policy::Greedy, solver, s, roll, list, rng);
                    } else {
                        pick = chooseSoftmax(solver, s, list, lv.t, rng);
                    }
                    if (list.size > 1) {
                        double loss = (top - v[pick]) * 100;
                        lossSum += loss;
                        best += loss <= 1e-7;
                        ++decisions;
                    }
                }
                const Move& m = list[pick];
                s = apply(s, m);
                if (!m.extraTurn) testedToMove = !testedToMove;
            }
            // The player to move in a finished game lost.
            wins += !testedToMove;
        }
        std::printf("%-18s %9.3f %9.1f%% %11.1f%% %10ld\n", lv.name.c_str(), lossSum / decisions,
                    100.0 * best / decisions, 100.0 * wins / games, decisions);
    }
    return 0;
}

// Interval iteration over every pair; certifies every decision and writes the policy
// files. Also bounds the error of the value-iteration solution in data/ rigorously.
int certify(int threads, double targetGap) {
    Indexer ix;
    Certifier cert(ix);
    cert.setThreads(threads);
    std::string logPath = kDataDir + "/uncertified.txt";
    std::FILE* log = std::fopen(logPath.c_str(), "w");
    if (!log) {
        std::perror(logPath.c_str());
        return 1;
    }
    long decisions = 0, certified = 0;
    double minMargin = 1, worstGap = 0, worstMainErr = 0, worstMainOutside = 0;
    std::printf("%-6s %7s %8s %10s %12s %12s %10s %12s\n", "pair", "sweeps", "seconds", "max gap",
                "decisions", "certified", "min margin", "|V_main-V*|<=");
    forEachPair(kPieces, [&](int x, int y) {
        Certifier::PairStats st = cert.solvePair(x, y, targetGap, true);
        long pd = 0, pc = 0;
        double pm = 1, mainErr = 0;
        for (int k = 0; k < (x == y ? 1 : 2); ++k) {
            int a = k ? y : x, b = k ? x : y;
            std::vector<uint16_t> policy;
            Certifier::ClassCheck c = cert.certifyClass(a, b, policy, log);
            savePolicy(kDataDir, a, b, policy);
            pd += c.decisions;
            pc += c.certified;
            pm = std::min(pm, c.minMargin);
            worstGap = std::max(worstGap, c.maxGap);
            // Rigorous error of the value-iteration solution: V* lies in [lo, hi].
            Solver mainSolution(ix);
            if (mainSolution.load(kDataDir, a, b)) {
                const auto& v = mainSolution.values(a, b);
                const auto& lo = cert.lo(a, b);
                const auto& hi = cert.hi(a, b);
                for (size_t i = 0; i < v.size(); ++i) {
                    mainErr = std::max(mainErr, std::max(v[i] - lo[i], hi[i] - v[i]));
                    worstMainOutside = std::max(worstMainOutside, std::max(lo[i] - v[i], v[i] - hi[i]));
                }
            }
        }
        decisions += pd;
        certified += pc;
        minMargin = std::min(minMargin, pm);
        worstMainErr = std::max(worstMainErr, mainErr);
        std::printf("(%d,%d)  %7d %8.1f %10.2e %12ld %12ld %10.2e %12.2e\n", x, y, st.sweeps, st.seconds,
                    st.maxGap, pd, pc, pm, mainErr);
        std::fflush(stdout);
        std::fflush(log);
    });
    std::fclose(log);
    std::printf("\nall pairs: %ld decisions, %ld certified, %ld NOT certified (listed in %s)\n",
                decisions, certified, decisions - certified, logPath.c_str());
    std::printf("smallest certified margin %.3e; largest bound gap %.3e\n", minMargin, worstGap);
    std::printf("value-iteration solution in %s: |V_main - V*| <= %.3e everywhere "
                "(max distance outside the bounds: %.3e)\n",
                kDataDir.c_str(), worstMainErr, worstMainOutside);
    return decisions == certified ? 0 : 1;
}

// Compares the certified policy files with the move the value-iteration solution picks
// (argmax of moveValue) for every state and roll.
int policyCheck() {
    Indexer ix;
    Solver solver(ix);
    bool ok = true;
    forEachPair(kPieces, [&](int x, int y) { ok = ok && loadPair(solver, x, y); });
    if (!ok) {
        std::fprintf(stderr, "the full game must be solved first\n");
        return 1;
    }
    long checked = 0, mismatches = 0;
    for (int x = 1; x <= kPieces; ++x)
        for (int y = 1; y <= kPieces; ++y) {
            std::vector<uint16_t> policy;
            if (!loadPolicy(kDataDir, x, y, ix.classSize(x, y), policy)) {
                std::fprintf(stderr, "missing %s\n", policyFile(kDataDir, x, y).c_str());
                return 1;
            }
            ix.forEach(x, y, [&](uint32_t i, const State& s) {
                for (int roll = 1; roll <= kMaxRoll; ++roll) {
                    MoveList list = legalMoves(s, roll);
                    int b = solver.bestMove(s, roll);
                    uint16_t expect = b < 0 ? kNoMove : uint16_t(list[b].from);
                    mismatches += (policy[i] >> (4 * (roll - 1)) & 0xF) != expect;
                    ++checked;
                }
            });
        }
    std::printf("%ld (state, roll) entries checked, %ld differ from the value-iteration argmax\n",
                checked, mismatches);
    return mismatches == 0 ? 0 : 1;
}

// Loads every class (for commands that need the whole game).
bool loadAll(Solver& solver) {
    bool ok = true;
    forEachPair(kPieces, [&](int x, int y) { ok = ok && loadPair(solver, x, y); });
    if (!ok) std::fprintf(stderr, "the full game must be solved first (ur solve 7)\n");
    return ok;
}

int dataset(long games, double t, const std::string& path) {
    Indexer ix;
    Solver solver(ix);
    return loadAll(solver) ? writeDataset(solver, games, t, path) : 1;
}

// spec is either a model file (see loadHeuristic) or comma-separated weights, one per
// feature in Feature order.
int heval(long games, const std::string& spec) {
    Heuristic h;
    if (spec.find(',') == std::string::npos) {
        std::string error;
        if (!loadHeuristic(spec, h, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 2;
        }
    } else {
        std::vector<double> w;
        std::istringstream in(spec);
        for (std::string tok; std::getline(in, tok, ',');) w.push_back(std::atof(tok.c_str()));
        if (w.size() != size_t(kNumFeatures)) {
            std::fprintf(stderr, "need %d weights, in this order:", int(kNumFeatures));
            for (const char* n : kFeatureNames) std::fprintf(stderr, " %s", n);
            std::fprintf(stderr, "\n");
            return 2;
        }
        h = heuristicFromWeights(w);
    }
    Indexer ix;
    Solver solver(ix);
    return loadAll(solver) ? evaluateHeuristic(solver, games, h) : 1;
}

// Loads every class and serves the practice UI.
int serveUi(int port) {
    Indexer ix;
    Solver solver(ix);
    bool ok = true;
    forEachPair(kPieces, [&](int x, int y) { ok = ok && loadPair(solver, x, y); });
    if (!ok) {
        std::fprintf(stderr, "the full game must be solved first (ur solve 7)\n");
        return 1;
    }
    // The rule card (heuristics/README.md) is optional; the UI shows its scores if present.
    Heuristic card;
    std::string error;
    bool haveCard = loadHeuristic("heuristics/card.model", card, error);
    if (!haveCard) std::fprintf(stderr, "no rule card scores: %s\n", error.c_str());
    return serve(solver, port, "web", haveCard ? &card : nullptr);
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
    if (cmd == "query" && argc == 6) return query(argv);
    if (cmd == "import-rgu" && argc == 4) {
        Indexer ix;
        return importRgu(ix, argv[2], argv[3]);
    }
    if (cmd == "dataset" && argc == 5) return dataset(std::atol(argv[2]), std::atof(argv[3]), argv[4]);
    if (cmd == "heval" && argc == 4) return heval(std::atol(argv[2]), argv[3]);
    if (cmd == "certify")
        return certify(argc > 2 ? std::atoi(argv[2]) : int(std::thread::hardware_concurrency()),
                       argc > 3 ? std::atof(argv[3]) : 1e-12);
    if (cmd == "policycheck") return policyCheck();
    if (cmd == "calibrate")
        return calibrate(argc > 2 ? std::atol(argv[2]) : 20000, argc > 3 ? argv[3] : "0.3,1,3,8,25");
    if (cmd == "serve") return serveUi(argc > 2 ? std::atoi(argv[2]) : 8765);
    int n = argc > 2 ? std::atoi(argv[2]) : kPieces;
    if (n < 1 || n > kPieces) {
        usage();
        return 2;
    }
    if (cmd == "solve")
        return solve(n, argc > 3 ? std::atof(argv[3]) : 1e-13,
                     argc > 4 ? std::atoi(argv[4]) : int(std::thread::hardware_concurrency()));
    if (cmd == "check") return check(n);
    if (cmd == "sim")
        return sim(n, argc > 3 ? std::atol(argv[3]) : 100000,
                   argc > 4 ? std::strtoull(argv[4], nullptr, 10) : 1);
    if (cmd == "stats") return stats(n);
    if (cmd == "dump" && argc == 4) return dump(n, std::atoi(argv[3]));
    usage();
    return 2;
}
