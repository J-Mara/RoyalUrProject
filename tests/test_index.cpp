#include <random>
#include <vector>

#include "index.h"
#include "rgu.h"
#include "test_framework.h"

using namespace ur;

namespace {

const Indexer& indexer() {
    static Indexer ix;
    return ix;
}

// Shared squares 5..12 are bits 4..11.
constexpr uint16_t kSharedBits = 0x0FF0;

}  // namespace

TEST(class_sizes_match_independent_count) {
    // From an independent combinatorial count (and brute force for (1,1), (2,3)).
    const Indexer& ix = indexer();
    CHECK_EQ(ix.classSize(1, 1), 217u);
    CHECK_EQ(ix.classSize(2, 3), 39880u);
    CHECK_EQ(ix.classSize(3, 2), 39880u);
    CHECK_EQ(ix.classSize(4, 4), 1187523u);
    CHECK_EQ(ix.classSize(7, 6), 14799228u);
    CHECK_EQ(ix.classSize(7, 7), 18746644u);
    uint64_t total = 0;
    for (int x = 1; x <= kPieces; ++x)
        for (int y = 1; y <= kPieces; ++y) total += ix.classSize(x, y);
    CHECK_EQ(total, 137870097ull);
}

TEST(index_is_bijection_on_small_classes_by_brute_force) {
    // Enumerate every pair of boards directly, independent of the indexer's own
    // iteration order, and check each valid state gets a distinct in-range index.
    const Indexer& ix = indexer();
    for (int x = 1; x <= 4; ++x) {
        for (int y = 1; y <= 4; ++y) {
            std::vector<uint16_t> mine, theirs;
            for (int b = 0; b < (1 << kPathLen); ++b) {
                if (__builtin_popcount(b) <= x) mine.push_back(uint16_t(b));
                if (__builtin_popcount(b) <= y) theirs.push_back(uint16_t(b));
            }
            std::vector<char> seen(ix.classSize(x, y), 0);
            uint32_t count = 0;
            bool ok = true;
            for (uint16_t a : mine) {
                for (uint16_t b : theirs) {
                    if (a & b & kSharedBits) continue;
                    State s;
                    s.board = {a, b};
                    s.waiting = {uint8_t(x - __builtin_popcount(a)),
                                 uint8_t(y - __builtin_popcount(b))};
                    uint32_t i = ix.index(s);
                    if (i >= seen.size() || seen[i] || ix.state(x, y, i) != s) {
                        ok = false;
                        break;
                    }
                    seen[i] = 1;
                    ++count;
                }
                if (!ok) break;
            }
            CHECK(ok);
            CHECK_EQ(count, ix.classSize(x, y));
        }
    }
}

TEST(for_each_round_trips_on_every_class) {
    const Indexer& ix = indexer();
    long bad = 0;
    for (int x = 1; x <= kPieces; ++x) {
        for (int y = 1; y <= kPieces; ++y) {
            uint32_t expected = 0;
            ix.forEach(x, y, [&](uint32_t i, const State& s) {
                bool good = i == expected++ && unscored(s, 0) == x && unscored(s, 1) == y &&
                            !(s.board[0] & s.board[1] & kSharedBits) && ix.index(s) == i;
                // state() uses a binary search; spot-check it on a stride.
                if (i % 97 == 0) good = good && ix.state(x, y, i) == s;
                bad += !good;
            });
            CHECK_EQ(expected, ix.classSize(x, y));
        }
    }
    CHECK_EQ(bad, 0L);
}

TEST(states_from_random_games_round_trip) {
    const Indexer& ix = indexer();
    std::mt19937 rng(7);
    std::discrete_distribution<int> dice(kRollWeight.begin(), kRollWeight.end());
    long bad = 0;
    for (int g = 0; g < 2000; ++g) {
        State s;
        while (!s.gameOver()) {
            int x = unscored(s, 0), y = unscored(s, 1);
            bad += ix.state(x, y, ix.index(s)) != s;
            MoveList list = legalMoves(s, dice(rng));
            s = list.empty() ? pass(s) : apply(s, list[int(rng() % unsigned(list.size))]);
        }
    }
    CHECK_EQ(bad, 0L);
}

TEST(rgu_keys_match_royalur_encoding) {
    // Spot values from RoyalUr.net's published Finkel table (data/external/finkel_f64.rgu):
    // the start position has key 7<<25 | 7<<28 (empty board, 7 waiting each).
    State start;
    CHECK_EQ(rguKey(start), (7u << 25) | (7u << 28));
    // Square 4 is safe-lane bit 0, square 13 bit 5; light (mover) lane sits at bit 19.
    State s = start;
    s.board[0] = uint16_t(1u << 3);  // mover on square 4
    s.waiting[0] = 6;
    CHECK_EQ(rguKey(s), (1u << 19) | (7u << 25) | (6u << 28));
    s.board[1] = uint16_t(1u << 12);  // opponent on square 13
    s.waiting[1] = 6;
    CHECK_EQ(rguKey(s), (1u << 5) | (1u << 19) | (6u << 25) | (6u << 28));
}
