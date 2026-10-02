#include "index.h"

#include <algorithm>

namespace ur {

Indexer::Indexer() {
    for (int m = 0; m < 256; ++m) {
        int v = 0, p = 1;
        for (int b = 0; b < 8; ++b, p *= 3)
            if (m >> b & 1) v += p;
        ternary_[m] = uint16_t(v);
    }
    for (int code = 0; code < kShared; ++code) {
        int mine = 0, theirs = 0;
        for (int b = 0, c = code; b < 8; ++b, c /= 3) {
            if (c % 3 == 1) mine |= 1 << b;
            if (c % 3 == 2) theirs |= 1 << b;
        }
        sharedMasks_[code] = {uint8_t(mine), uint8_t(theirs)};
    }
    for (int l = 0; l <= 6; ++l) {
        int n = 0;
        for (int m = 0; m < 64; ++m) {
            if (__builtin_popcount(m) > l) continue;
            privRank_[l][m] = uint8_t(n);
            privUnrank_[l][n++] = uint8_t(m);
        }
        privCount_[l] = n;
    }
    sharedBase_.assign(kPieces + 1, std::vector<std::vector<uint32_t>>(kPieces + 1));
    for (int x = 1; x <= kPieces; ++x) {
        for (int y = 1; y <= kPieces; ++y) {
            auto& base = sharedBase_[x][y];
            base.assign(kShared + 1, 0);
            for (int code = 0; code < kShared; ++code) {
                int a = __builtin_popcount(sharedMasks_[code][0]);
                int c = __builtin_popcount(sharedMasks_[code][1]);
                uint32_t block = 0;
                if (a <= x && c <= y) block = uint32_t(privCount_[limit(x, a)] * privCount_[limit(y, c)]);
                base[code + 1] = base[code] + block;
            }
        }
    }
}

uint32_t Indexer::index(const State& s) const {
    int x = unscored(s, 0), y = unscored(s, 1);
    int mine = sharedMask(s.board[0]), theirs = sharedMask(s.board[1]);
    int code = ternary_[mine] + 2 * ternary_[theirs];
    int lm = limit(x, __builtin_popcount(mine)), lt = limit(y, __builtin_popcount(theirs));
    return sharedBase_[x][y][code] +
           uint32_t(privRank_[lm][privateMask(s.board[0])] * privCount_[lt] +
                    privRank_[lt][privateMask(s.board[1])]);
}

State Indexer::state(int x, int y, uint32_t index) const {
    const auto& base = sharedBase_[x][y];
    int code = int(std::upper_bound(base.begin(), base.end(), index) - base.begin()) - 1;
    int mine = sharedMasks_[code][0], theirs = sharedMasks_[code][1];
    int lm = limit(x, __builtin_popcount(mine)), lt = limit(y, __builtin_popcount(theirs));
    uint32_t r = index - base[code];
    State s;
    s.board[0] = boardFrom(privUnrank_[lm][r / privCount_[lt]], mine);
    s.board[1] = boardFrom(privUnrank_[lt][r % privCount_[lt]], theirs);
    s.waiting[0] = uint8_t(x - s.onBoard(0));
    s.waiting[1] = uint8_t(y - s.onBoard(1));
    return s;
}

}  // namespace ur
