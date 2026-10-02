// Differential test: an independent, deliberately naive rules implementation that
// tracks every piece individually with absolute player identities. Random games are
// played and the engine's legal moves and resulting positions are compared against it
// at every ply.

#include <algorithm>
#include <random>
#include <set>
#include <utility>

#include "test_framework.h"
#include "ur.h"

namespace {

constexpr int kWaiting = 0, kDone = 15;

struct RefGame {
    int pos[2][7];  // 0 = waiting, 1..14 = path square, 15 = finished
    int toMove = 0;

    RefGame() {
        for (auto& side : pos)
            for (int& p : side) p = kWaiting;
    }

    static bool rosette(int sq) { return sq == 4 || sq == 8 || sq == 14; }
    static bool shared(int sq) { return sq >= 5 && sq <= 12; }

    int winner() const {
        for (int p = 0; p < 2; ++p)
            if (std::all_of(pos[p], pos[p] + 7, [](int x) { return x == kDone; })) return p;
        return -1;
    }

    // (from, to) pairs, deduplicated since pieces on the same square are interchangeable.
    std::set<std::pair<int, int>> moves(int roll) const {
        std::set<std::pair<int, int>> out;
        if (roll == 0 || winner() >= 0) return out;
        int me = toMove, them = 1 - toMove;
        for (int i = 0; i < 7; ++i) {
            int from = pos[me][i];
            if (from == kDone) continue;
            int to = from + roll;
            if (to > kDone) continue;
            if (to < kDone) {
                bool own = false, theirs = false;
                for (int j = 0; j < 7; ++j) {
                    own |= pos[me][j] == to;
                    theirs |= shared(to) && pos[them][j] == to;
                }
                if (own || (theirs && rosette(to))) continue;
            }
            out.insert({from, to});
        }
        return out;
    }

    void play(int from, int to) {
        int me = toMove, them = 1 - toMove;
        for (int i = 0; i < 7; ++i) {
            if (pos[me][i] == from) {
                pos[me][i] = to;
                break;
            }
        }
        if (shared(to))
            for (int j = 0; j < 7; ++j)
                if (pos[them][j] == to) pos[them][j] = kWaiting;
        if (!rosette(to)) toMove = them;
    }

    void passTurn() { toMove = 1 - toMove; }

    ur::State toState() const {
        ur::State s;
        s.board = {0, 0};
        s.waiting = {0, 0};
        for (int side = 0; side < 2; ++side) {
            int player = side == 0 ? toMove : 1 - toMove;
            for (int p : pos[player]) {
                if (p == kWaiting) ++s.waiting[side];
                else if (p != kDone) s.board[side] |= uint16_t(1u << (p - 1));
            }
        }
        return s;
    }
};

}  // namespace

TEST(engine_matches_reference_in_random_games) {
    std::mt19937 rng(12345);
    std::discrete_distribution<int> dice(ur::kRollWeight.begin(), ur::kRollWeight.end());
    const int kGames = 20000;
    long plies = 0, captures = 0, extraTurns = 0, passes = 0;

    for (int g = 0; g < kGames; ++g) {
        RefGame ref;
        ur::State s;
        for (int ply = 0; ref.winner() < 0; ++ply) {
            if (ply > 100000) {
                CHECK(!"game did not terminate");
                return;
            }
            if (s != ref.toState()) {
                CHECK(!"engine state diverged from reference");
                return;
            }
            CHECK(!s.gameOver());
            CHECK_EQ(int(s.waiting[0]) + s.onBoard(0) + s.finished(0), ur::kPieces);
            CHECK(s.finished(0) >= 0 && s.finished(1) >= 0);

            int roll = dice(rng);
            ur::MoveList list = ur::legalMoves(s, roll);
            std::set<std::pair<int, int>> got;
            for (const ur::Move& m : list) got.insert({m.from, m.to});
            if (got != ref.moves(roll)) {
                CHECK(!"legal move sets differ");
                std::cerr << ur::render(s) << "roll " << roll << '\n';
                return;
            }
            CHECK_EQ(int(got.size()), list.size);  // no duplicate moves

            ++plies;
            if (list.empty()) {
                ++passes;
                s = ur::pass(s);
                ref.passTurn();
                continue;
            }
            const ur::Move& m = list[int(rng() % unsigned(list.size))];
            captures += m.capture;
            extraTurns += m.extraTurn;
            s = ur::apply(s, m);
            ref.play(m.from, m.to);
        }
        CHECK(s.gameOver());
    }
    // Make sure the random games actually exercised the interesting rules.
    CHECK(captures > 0);
    CHECK(extraTurns > 0);
    CHECK(passes > 0);
    std::cout << "  reference check: " << kGames << " games, " << plies << " plies, "
              << captures << " captures, " << extraTurns << " extra turns, " << passes
              << " passes\n";
}
