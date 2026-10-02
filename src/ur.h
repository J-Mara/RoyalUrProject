#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace ur {

constexpr int kPieces = 7;
constexpr int kPathLen = 14;  // path squares 1..14 are on the board
constexpr int kExit = 15;     // moving to "square 15" bears a piece off
constexpr int kMaxRoll = 4;

// Weight of each roll 0..4 (four binary dice), out of kRollTotal.
constexpr std::array<int, kMaxRoll + 1> kRollWeight = {1, 4, 6, 4, 1};
constexpr int kRollTotal = 16;

constexpr bool isRosette(int sq) { return sq == 4 || sq == 8 || sq == 14; }
constexpr bool isShared(int sq) { return sq >= 5 && sq <= 12; }

// A position, always seen from the player about to move: side 0 is "me", side 1 is
// the opponent. Pieces are interchangeable, so a side is fully described by which
// path squares it occupies plus how many pieces are still waiting to enter; the rest
// have finished. Shared squares 5..12 are the same physical cells for both sides.
struct State {
    std::array<uint16_t, 2> board{};  // bit (sq - 1) set => piece on path square sq
    std::array<uint8_t, 2> waiting{{kPieces, kPieces}};

    bool has(int side, int sq) const { return board[side] >> (sq - 1) & 1; }
    int onBoard(int side) const { return __builtin_popcount(board[side]); }
    int finished(int side) const { return kPieces - waiting[side] - onBoard(side); }

    // The previous mover bore off their last piece, so the player to move has lost.
    bool gameOver() const { return finished(1) == kPieces; }

    // The same position from the other player's point of view.
    State flipped() const;

    bool operator==(const State& o) const { return board == o.board && waiting == o.waiting; }
    bool operator!=(const State& o) const { return !(*this == o); }
};

struct Move {
    int8_t from;     // 0 = enter a waiting piece
    int8_t to;       // kExit = bear off
    bool capture;
    bool extraTurn;  // landed on a rosette
};

// At most one move per occupied square plus one entering move, and only 7 pieces.
struct MoveList {
    std::array<Move, kPieces> moves;
    int size = 0;

    const Move* begin() const { return moves.data(); }
    const Move* end() const { return moves.data() + size; }
    const Move& operator[](int i) const { return moves[i]; }
    bool empty() const { return size == 0; }
};

// Legal moves for the player to move with the given roll, ordered by from-square.
// Empty for a roll of 0, a finished game, or when every move is blocked; in all of
// those cases the turn passes.
MoveList legalMoves(const State& s, int roll);

// Position after the move, seen by whoever moves next: the same player on an extra
// turn, otherwise the opponent.
State apply(const State& s, const Move& m);

// Position after the turn passes without a move.
inline State pass(const State& s) { return s.flipped(); }

// Board masks as text: comma-separated path squares ("1,6,13"), or "-" for none.
std::string formatSquares(uint16_t board);
// Inverse of formatSquares; false on malformed input or repeated squares.
bool parseSquares(const std::string& text, uint16_t& board);

// The board as text, with the player to move as X (bottom row) and the opponent as O.
std::string render(const State& s);

}  // namespace ur
