#include "certify.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <thread>

namespace ur {

namespace {

constexpr char kMagic[4] = {'U', 'R', 'P', '1'};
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

std::string policyFile(const std::string& dir, int x, int y) {
    return dir + "/policy_" + std::to_string(x) + "_" + std::to_string(y) + ".bin";
}

Certifier::Certifier(const Indexer& ix) : ix_(ix) {
    lo_.assign(kPieces + 1, std::vector<std::vector<double>>(kPieces + 1));
    hi_.assign(kPieces + 1, std::vector<std::vector<double>>(kPieces + 1));
}

Certifier::Bounds Certifier::bounds(const State& s) const {
    int x = unscored(s, 0), y = unscored(s, 1);
    uint32_t i = ix_.index(s);
    return {loadValue(lo_[x][y][i]), loadValue(hi_[x][y][i])};
}

Certifier::Bounds Certifier::moveBounds(const State& s, const Move& m) const {
    State t = apply(s, m);
    if (m.extraTurn) return bounds(t);
    if (t.gameOver()) return {1.0, 1.0};
    Bounds b = bounds(t);
    return {1.0 - b.hi, 1.0 - b.lo};
}

double Certifier::sweepCodes(int x, int y, int codeBegin, int codeEnd) {
    std::vector<double>& lo = lo_[x][y];
    std::vector<double>& hi = hi_[x][y];
    double maxGap = 0;
    ix_.forEachInCodes(x, y, codeBegin, codeEnd, [&](uint32_t i, const State& s) {
        Bounds f = bounds(s.flipped());
        Bounds pass{1.0 - f.hi, 1.0 - f.lo};
        double sumLo = kRollWeight[0] * pass.lo, sumHi = kRollWeight[0] * pass.hi;
        for (int roll = 1; roll <= kMaxRoll; ++roll) {
            MoveList list = legalMoves(s, roll);
            Bounds best = list.empty() ? pass : Bounds{0.0, 0.0};
            for (const Move& m : list) {
                Bounds b = moveBounds(s, m);
                best.lo = std::max(best.lo, b.lo);
                best.hi = std::max(best.hi, b.hi);
            }
            sumLo += kRollWeight[roll] * best.lo;
            sumHi += kRollWeight[roll] * best.hi;
        }
        // Old and new bounds are both valid, so keep the tighter of each.
        double nlo = std::max(loadValue(lo[i]), std::max(0.0, sumLo / kRollTotal - kSlack));
        double nhi = std::min(loadValue(hi[i]), std::min(1.0, sumHi / kRollTotal + kSlack));
        storeValue(lo[i], nlo);
        storeValue(hi[i], nhi);
        maxGap = std::max(maxGap, nhi - nlo);
    });
    return maxGap;
}

double Certifier::sweep(int x, int y) {
    if (threads_ == 1 || ix_.classSize(x, y) < minParallelSize_) return sweepCodes(x, y, 0, kShared);
    constexpr int kBatch = 16;
    std::atomic<int> next{0};
    std::vector<double> gaps(size_t(threads_), 0.0);
    std::vector<std::thread> pool;
    for (int t = 0; t < threads_; ++t)
        pool.emplace_back([&, t] {
            for (int c; (c = next.fetch_add(kBatch)) < kShared;)
                gaps[size_t(t)] =
                    std::max(gaps[size_t(t)], sweepCodes(x, y, c, std::min(c + kBatch, kShared)));
        });
    for (auto& th : pool) th.join();
    return *std::max_element(gaps.begin(), gaps.end());
}

Certifier::PairStats Certifier::solvePair(int x, int y, double targetGap, bool verbose) {
    auto start = std::chrono::steady_clock::now();
    for (auto [a, b] : {std::pair<int, int>{x, y}, {y, x}}) {
        lo_[a][b].assign(ix_.classSize(a, b), 0.0);
        hi_[a][b].assign(ix_.classSize(a, b), 1.0);
    }
    PairStats st;
    double bestGap = 2;
    int sinceImproved = 0;
    while (true) {
        double gap = sweep(x, y);
        if (x != y) gap = std::max(gap, sweep(y, x));
        ++st.sweeps;
        st.maxGap = gap;
        if (gap < bestGap * (1 - 1e-3)) {
            bestGap = gap;
            sinceImproved = 0;
        } else {
            ++sinceImproved;
        }
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        bool done = gap < targetGap || sinceImproved >= 20;
        if (verbose && (st.sweeps % 10 == 0 || done))
            std::fprintf(stderr, "  (%d,%d) sweep %d  max gap %.3e  %.1fs\n", x, y, st.sweeps, gap, secs);
        if (done) {
            st.seconds = secs;
            return st;
        }
    }
}

Certifier::ClassCheck Certifier::certifyClass(int x, int y, std::vector<uint16_t>& policy,
                                              std::FILE* log) const {
    ClassCheck c;
    policy.assign(ix_.classSize(x, y), 0);
    const auto& lo = lo_[x][y];
    const auto& hi = hi_[x][y];
    ix_.forEach(x, y, [&](uint32_t i, const State& s) {
        c.maxGap = std::max(c.maxGap, hi[i] - lo[i]);
        uint16_t entry = 0;
        for (int roll = 1; roll <= kMaxRoll; ++roll) {
            MoveList list = legalMoves(s, roll);
            int pick = -1;
            if (list.size == 1) {
                pick = 0;
            } else if (list.size > 1) {
                Bounds b[kPieces];
                int best = 0;
                for (int k = 0; k < list.size; ++k) {
                    b[k] = moveBounds(s, list[k]);
                    if (b[k].lo > b[best].lo) best = k;
                }
                double otherHi = 0;
                for (int k = 0; k < list.size; ++k)
                    if (k != best) otherHi = std::max(otherHi, b[k].hi);
                double margin = b[best].lo - otherHi;
                ++c.decisions;
                c.minMargin = std::min(c.minMargin, margin);
                pick = best;
                if (margin > 0) {
                    ++c.certified;
                } else {
                    // Not certified: record it and fall back to the best midpoint.
                    for (int k = 0; k < list.size; ++k)
                        if (b[k].lo + b[k].hi > b[pick].lo + b[pick].hi) pick = k;
                    if (log)
                        std::fprintf(log, "%s %s %d %d roll %d margin %.3e\n",
                                     formatSquares(s.board[0]).c_str(), formatSquares(s.board[1]).c_str(),
                                     s.waiting[0], s.waiting[1], roll, margin);
                }
            }
            uint16_t nibble = pick < 0 ? kNoMove : uint16_t(list[pick].from);
            entry |= uint16_t(nibble << (4 * (roll - 1)));
        }
        policy[i] = entry;
    });
    return c;
}

void savePolicy(const std::string& dir, int x, int y, const std::vector<uint16_t>& policy) {
    Header h{};
    std::memcpy(h.magic, kMagic, 4);
    h.version = kFormatVersion;
    h.x = uint32_t(x);
    h.y = uint32_t(y);
    h.count = policy.size();
    std::string path = policyFile(dir, x, y), tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(&h), sizeof h);
        out.write(reinterpret_cast<const char*>(policy.data()),
                  std::streamsize(policy.size() * sizeof(uint16_t)));
        if (!out) throw std::runtime_error("failed writing " + tmp);
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) throw std::runtime_error("failed renaming " + tmp);
}

bool loadPolicy(const std::string& dir, int x, int y, uint32_t count, std::vector<uint16_t>& policy) {
    std::ifstream in(policyFile(dir, x, y), std::ios::binary);
    if (!in) return false;
    Header h;
    in.read(reinterpret_cast<char*>(&h), sizeof h);
    if (!in || std::memcmp(h.magic, kMagic, 4) != 0 || h.version != kFormatVersion ||
        int(h.x) != x || int(h.y) != y || h.count != count)
        throw std::runtime_error("bad header in " + policyFile(dir, x, y));
    policy.resize(count);
    in.read(reinterpret_cast<char*>(policy.data()), std::streamsize(count * sizeof(uint16_t)));
    if (!in) throw std::runtime_error("truncated " + policyFile(dir, x, y));
    return true;
}

}  // namespace ur
