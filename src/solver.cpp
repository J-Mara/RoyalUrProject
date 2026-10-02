#include "solver.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace ur {

namespace {

constexpr char kMagic[4] = {'U', 'R', 'V', '1'};
constexpr uint32_t kFormatVersion = 1;

struct Header {
    char magic[4];
    uint32_t version;
    uint32_t x, y;
    uint64_t count;
    uint64_t reserved;
};
static_assert(sizeof(Header) == 32, "header layout");

}  // namespace

std::string classFile(const std::string& dir, int x, int y) {
    return dir + "/values_" + std::to_string(x) + "_" + std::to_string(y) + ".bin";
}

Solver::Solver(const Indexer& ix) : ix_(ix) {
    values_.assign(kPieces + 1, std::vector<std::vector<double>>(kPieces + 1));
}

double Solver::moveValue(const State& s, const Move& m) const {
    State t = apply(s, m);
    if (m.extraTurn) return value(t);
    if (t.gameOver()) return 1.0;
    return 1.0 - value(t);
}

double Solver::bellman(const State& s) const {
    double passValue = 1.0 - value(s.flipped());
    double total = kRollWeight[0] * passValue;
    for (int roll = 1; roll <= kMaxRoll; ++roll) {
        MoveList list = legalMoves(s, roll);
        double best = list.empty() ? passValue : 0.0;
        for (const Move& m : list) best = std::max(best, moveValue(s, m));
        total += kRollWeight[roll] * best;
    }
    return total / kRollTotal;
}

int Solver::bestMove(const State& s, int roll) const {
    MoveList list = legalMoves(s, roll);
    int best = -1;
    double bestValue = -1.0;
    for (int i = 0; i < list.size; ++i) {
        double v = moveValue(s, list[i]);
        if (v > bestValue) {
            bestValue = v;
            best = i;
        }
    }
    return best;
}

double Solver::sweepCodes(int x, int y, int codeBegin, int codeEnd) {
    std::vector<double>& v = values_[x][y];
    double delta = 0;
    ix_.forEachInCodes(x, y, codeBegin, codeEnd, [&](uint32_t i, const State& s) {
        double nv = bellman(s);
        delta = std::max(delta, std::fabs(nv - loadValue(v[i])));
        storeValue(v[i], nv);
    });
    return delta;
}

double Solver::sweep(int x, int y) {
    if (threads_ == 1 || ix_.classSize(x, y) < minParallelSize_) return sweepCodes(x, y, 0, kShared);
    // Threads take small batches of shared-row codes from a common counter, so fast
    // and slow cores stay balanced. Each thread updates its batch in place and sees
    // other threads' updates as they land (asynchronous Gauss-Seidel), which still
    // converges to the same fixed point.
    constexpr int kBatch = 16;
    std::atomic<int> next{0};
    std::vector<double> deltas(size_t(threads_), 0.0);
    std::vector<std::thread> pool;
    for (int t = 0; t < threads_; ++t)
        pool.emplace_back([&, t] {
            for (int c; (c = next.fetch_add(kBatch)) < kShared;)
                deltas[size_t(t)] =
                    std::max(deltas[size_t(t)], sweepCodes(x, y, c, std::min(c + kBatch, kShared)));
        });
    for (auto& th : pool) th.join();
    return *std::max_element(deltas.begin(), deltas.end());
}

Solver::Stats Solver::solvePair(int x, int y, double tol, bool verbose) {
    auto start = std::chrono::steady_clock::now();
    for (auto [a, b] : {std::pair<int, int>{x, y}, {y, x}})
        if (values_[a][b].empty()) values_[a][b].assign(ix_.classSize(a, b), 0.5);
    Stats st;
    while (true) {
        double delta = sweep(x, y);
        if (x != y) delta = std::max(delta, sweep(y, x));
        ++st.sweeps;
        st.lastDelta = delta;
        double secs =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (verbose && (st.sweeps % 10 == 0 || delta < tol))
            std::fprintf(stderr, "  (%d,%d) sweep %d  delta %.3e  %.1fs\n", x, y, st.sweeps,
                         delta, secs);
        if (delta < tol) {
            st.seconds = secs;
            return st;
        }
    }
}

bool Solver::load(const std::string& dir, int x, int y) {
    std::ifstream in(classFile(dir, x, y), std::ios::binary);
    if (!in) return false;
    Header h;
    in.read(reinterpret_cast<char*>(&h), sizeof h);
    if (!in || std::memcmp(h.magic, kMagic, 4) != 0 || h.version != kFormatVersion ||
        int(h.x) != x || int(h.y) != y || h.count != ix_.classSize(x, y))
        throw std::runtime_error("bad header in " + classFile(dir, x, y));
    std::vector<double>& v = values_[x][y];
    v.resize(h.count);
    in.read(reinterpret_cast<char*>(v.data()), std::streamsize(h.count * sizeof(double)));
    if (!in) throw std::runtime_error("truncated " + classFile(dir, x, y));
    return true;
}

void Solver::save(const std::string& dir, int x, int y) const {
    const std::vector<double>& v = values_[x][y];
    Header h{};
    std::memcpy(h.magic, kMagic, 4);
    h.version = kFormatVersion;
    h.x = uint32_t(x);
    h.y = uint32_t(y);
    h.count = v.size();
    std::string path = classFile(dir, x, y), tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(&h), sizeof h);
        out.write(reinterpret_cast<const char*>(v.data()), std::streamsize(v.size() * sizeof(double)));
        if (!out) throw std::runtime_error("failed writing " + tmp);
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0)
        throw std::runtime_error("failed renaming " + tmp);
}

}  // namespace ur
