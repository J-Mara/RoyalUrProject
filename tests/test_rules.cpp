// Targeted tests: one or more per rule in CLAUDE.md.

#include <initializer_list>

#include "test_framework.h"
#include "ur.h"

using namespace ur;

namespace {

// Build a position from the mover's and opponent's occupied path squares. Pieces not
// listed and not waiting have finished.
State make(std::initializer_list<int> mine, int myWaiting, std::initializer_list<int> theirs,
           int theirWaiting) {
    State s;
    s.board = {0, 0};
    for (int sq : mine) s.board[0] |= uint16_t(1u << (sq - 1));
    for (int sq : theirs) s.board[1] |= uint16_t(1u << (sq - 1));
    s.waiting = {uint8_t(myWaiting), uint8_t(theirWaiting)};
    return s;
}

const Move* find(const MoveList& list, int from) {
    for (const Move& m : list)
        if (m.from == from) return &m;
    return nullptr;
}

}  // namespace

TEST(roll_distribution_sums_to_total) {
    int sum = 0;
    for (int w : kRollWeight) sum += w;
    CHECK_EQ(sum, kRollTotal);
}

TEST(initial_position) {
    State s;
    CHECK_EQ(s.finished(0), 0);
    CHECK_EQ(s.finished(1), 0);
    CHECK(!s.gameOver());
    CHECK(legalMoves(s, 0).empty());
    for (int roll = 1; roll <= kMaxRoll; ++roll) {
        MoveList list = legalMoves(s, roll);
        CHECK_EQ(list.size, 1);
        CHECK_EQ(int(list[0].from), 0);
        CHECK_EQ(int(list[0].to), roll);
        CHECK_EQ(list[0].extraTurn, roll == 4);
    }
}

TEST(entering_moves_a_waiting_piece_onto_the_board) {
    State s;
    State t = apply(s, legalMoves(s, 2)[0]);
    // Turn passes, so the mover is now side 1.
    CHECK_EQ(int(t.waiting[1]), 6);
    CHECK(t.has(1, 2));
    CHECK_EQ(int(t.waiting[0]), 7);
}

TEST(cannot_enter_with_none_waiting) {
    State s = make({1}, 0, {}, 7);  // 6 finished, 1 on board
    MoveList list = legalMoves(s, 2);
    CHECK_EQ(list.size, 1);
    CHECK_EQ(int(list[0].from), 1);
}

TEST(cannot_land_on_own_piece) {
    State s = make({2}, 6, {}, 7);
    MoveList list = legalMoves(s, 2);
    CHECK(find(list, 0) == nullptr);  // would land on own piece at 2
    CHECK(find(list, 2) != nullptr);
}

TEST(capture_on_shared_square) {
    State s = make({3}, 6, {6}, 6);
    const Move* m = find(legalMoves(s, 3), 3);
    CHECK(m != nullptr);
    if (!m) return;
    CHECK(m->capture);
    CHECK(!m->extraTurn);
    State t = apply(s, *m);  // turn passes: the captured side is now to move
    CHECK(!t.has(0, 6));
    CHECK_EQ(int(t.waiting[0]), 7);
    CHECK(t.has(1, 6));
}

TEST(opponent_on_central_rosette_is_safe) {
    State s = make({5}, 6, {8}, 6);
    CHECK(find(legalMoves(s, 3), 5) == nullptr);
    // Passing over it is fine.
    const Move* m = find(legalMoves(s, 4), 5);
    CHECK(m != nullptr && m->to == 9 && !m->capture);
}

TEST(private_squares_do_not_interact) {
    // Opponent pieces on their own private squares (incl. rosettes 4 and 14) are
    // on different physical cells from mine.
    State s = make({1, 10}, 5, {4, 13, 14}, 4);
    MoveList list = legalMoves(s, 3);
    const Move* a = find(list, 1);
    CHECK(a != nullptr && a->to == 4 && !a->capture && a->extraTurn);
    const Move* b = find(list, 10);
    CHECK(b != nullptr && b->to == 13 && !b->capture);
}

TEST(rosette_landing_grants_extra_turn) {
    for (int target : {4, 8, 14}) {
        State s = make({target - 2}, 6, {}, 7);
        const Move* m = find(legalMoves(s, 2), target - 2);
        CHECK(m != nullptr && m->extraTurn);
        if (!m) continue;
        State t = apply(s, *m);
        CHECK(t.has(0, target));  // same player still to move
        CHECK_EQ(int(t.waiting[1]), 7);
    }
}

TEST(non_rosette_landing_passes_turn) {
    State s = make({5}, 6, {}, 7);
    State t = apply(s, *find(legalMoves(s, 2), 5));
    CHECK(t.has(1, 7));
}

TEST(exit_requires_exact_roll) {
    State s = make({14}, 0, {}, 7);  // 6 finished
    CHECK_EQ(legalMoves(s, 1).size, 1);
    CHECK_EQ(int(legalMoves(s, 1)[0].to), kExit);
    for (int roll = 2; roll <= kMaxRoll; ++roll) CHECK(legalMoves(s, roll).empty());

    State s13 = make({13}, 0, {}, 7);
    CHECK_EQ(int(legalMoves(s13, 2)[0].to), kExit);
    CHECK(legalMoves(s13, 3).empty());
    CHECK(legalMoves(s13, 1)[0].extraTurn);  // 13 -> 14 is a rosette

    State s11 = make({11}, 0, {}, 7);
    CHECK_EQ(int(legalMoves(s11, 4)[0].to), kExit);
}

TEST(exit_does_not_grant_extra_turn) {
    State s = make({14, 5}, 0, {}, 7);
    const Move* m = find(legalMoves(s, 1), 14);
    CHECK(m != nullptr && !m->extraTurn && !m->capture);
    State t = apply(s, *m);
    CHECK_EQ(t.finished(1), 6);
    CHECK(t.has(1, 5));
}

TEST(no_legal_move_means_empty_list) {
    // Only piece is on 14 and the roll overshoots.
    CHECK(legalMoves(make({14}, 0, {}, 7), 3).empty());
    // Only piece would land on the opponent's safe central rosette.
    State tight = make({4}, 0, {8}, 6);
    CHECK(legalMoves(tight, 4).empty());
    CHECK(!legalMoves(tight, 3).empty());
    // Several pieces, each blocked differently: 2 -> 5 onto own piece, 5 -> 8 onto a
    // safe opponent.
    CHECK(legalMoves(make({2, 5}, 0, {8}, 6), 3).empty());
    CHECK(pass(tight) == tight.flipped());
}

TEST(winning_move_ends_game) {
    State s = make({14}, 0, {3}, 6);
    State t = apply(s, legalMoves(s, 1)[0]);
    CHECK(t.gameOver());
    CHECK_EQ(t.finished(1), kPieces);
    for (int roll = 0; roll <= kMaxRoll; ++roll) CHECK(legalMoves(t, roll).empty());
}

TEST(flip_is_an_involution) {
    State s = make({1, 6, 13}, 2, {5, 8}, 4);
    CHECK(s.flipped().flipped() == s);
    CHECK(s.flipped() != s);
}

TEST(render_shows_pieces) {
    State s = make({1, 6}, 5, {8, 14}, 5);
    std::string r = render(s);
    CHECK(r.find('X') != std::string::npos);
    CHECK(r.find('O') != std::string::npos);
    CHECK(r.find("X to move") != std::string::npos);
}

TEST(square_lists_round_trip) {
    uint16_t b = 0;
    CHECK(parseSquares("1,6,13", b));
    CHECK_EQ(formatSquares(b), std::string("1,6,13"));
    CHECK(parseSquares("-", b) && b == 0);
    CHECK_EQ(formatSquares(0), std::string("-"));
    CHECK(!parseSquares("0", b));
    CHECK(!parseSquares("15", b));
    CHECK(!parseSquares("3,3", b));
    CHECK(!parseSquares("1,,2", b));
    CHECK(!parseSquares("1x", b));
}
