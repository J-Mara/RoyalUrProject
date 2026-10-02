#pragma once

// Dense numbering of non-terminal states, one contiguous block per class.
//
// Class (x, y): the player to move has x pieces not yet scored, the opponent y
// (1 <= x, y <= 7). Within a class a state is ordered by
//   1. the shared row (squares 5..12) as a base-3 number, digit = 0 empty, 1 mine,
//      2 opponent's, square 5 least significant;
//   2. my private mask (squares 1..4, 13..14), among masks that fit beside the
//      shared pieces, in increasing mask order;
//   3. the opponent's private mask, likewise.
// Waiting counts are implied by the class, so every index is a real state and every
// state has exactly one index.

#include <array>
#include <cstdint>
#include <vector>

#include "ur.h"

namespace ur {

constexpr int kShared = 6561;  // 3^8 shared-row patterns

// Pieces not yet scored: waiting plus on the board.
inline int unscored(const State& s, int side) { return s.waiting[side] + s.onBoard(side); }

class Indexer {
public:
    Indexer();

    uint32_t classSize(int x, int y) const { return sharedBase_[x][y][kShared]; }

    // Index of s within its class (unscored(s, 0), unscored(s, 1)).
    uint32_t index(const State& s) const;

    // Inverse of index().
    State state(int x, int y, uint32_t index) const;

    // Calls fn(index, state) for every state of the class, in index order.
    template <typename Fn>
    void forEach(int x, int y, Fn&& fn) const {
        forEachInCodes(x, y, 0, kShared, fn);
    }

    // Same, restricted to shared-row codes [codeBegin, codeEnd): a contiguous index
    // range, so disjoint code ranges can be processed in parallel.
    template <typename Fn>
    void forEachInCodes(int x, int y, int codeBegin, int codeEnd, Fn&& fn) const;

private:
    static int privateMask(uint16_t board) { return (board & 0xF) | (board >> 12) << 4; }
    static int sharedMask(uint16_t board) { return board >> 4 & 0xFF; }
    static uint16_t boardFrom(int priv, int shared) {
        return uint16_t((priv & 0xF) | (shared << 4) | (priv >> 4) << 12);
    }

    std::array<uint16_t, 256> ternary_{};          // shared mask -> base-3 digits of 1
    std::array<std::array<uint8_t, 2>, kShared> sharedMasks_{};  // code -> (mine, theirs)
    std::array<std::array<uint8_t, 64>, 7> privRank_{};  // [limit][mask], limit = max pieces
    std::array<std::array<uint8_t, 64>, 7> privUnrank_{};
    std::array<int, 7> privCount_{};
    // [x][y][code] = number of states in class (x, y) whose shared code is < code.
    std::vector<std::vector<std::vector<uint32_t>>> sharedBase_;

    int limit(int unscored, int sharedPieces) const {
        int l = unscored - sharedPieces;
        return l > 6 ? 6 : l;
    }
};

template <typename Fn>
void Indexer::forEachInCodes(int x, int y, int codeBegin, int codeEnd, Fn&& fn) const {
    uint32_t i = sharedBase_[x][y][codeBegin];
    State s;
    for (int code = codeBegin; code < codeEnd; ++code) {
        if (sharedBase_[x][y][code + 1] == sharedBase_[x][y][code]) continue;
        int mine = sharedMasks_[code][0], theirs = sharedMasks_[code][1];
        int lm = limit(x, __builtin_popcount(mine)), lt = limit(y, __builtin_popcount(theirs));
        for (int r = 0; r < privCount_[lm]; ++r) {
            int pm = privUnrank_[lm][r];
            s.board[0] = boardFrom(pm, mine);
            s.waiting[0] = uint8_t(x - s.onBoard(0));
            for (int q = 0; q < privCount_[lt]; ++q) {
                s.board[1] = boardFrom(privUnrank_[lt][q], theirs);
                s.waiting[1] = uint8_t(y - s.onBoard(1));
                fn(i++, static_cast<const State&>(s));
            }
        }
    }
}

}  // namespace ur
