#include "ur.h"

#include <sstream>

namespace ur {

namespace {

uint16_t bit(int sq) { return uint16_t(1u << (sq - 1)); }

// Physical column (0..7) of a path square. Private squares 1..4 run right to left
// from column 3, the shared row runs left to right, and 13..14 come back from the end.
int column(int sq) {
    if (sq <= 4) return 4 - sq;
    if (sq <= 12) return sq - 5;
    return 20 - sq;
}

}  // namespace

State State::flipped() const {
    State t;
    t.board = {board[1], board[0]};
    t.waiting = {waiting[1], waiting[0]};
    return t;
}

MoveList legalMoves(const State& s, int roll) {
    MoveList list;
    if (roll <= 0 || s.gameOver()) return list;
    for (int from = 0; from <= kPathLen; ++from) {
        bool hasPiece = from == 0 ? s.waiting[0] > 0 : s.has(0, from);
        if (!hasPiece) continue;
        int to = from + roll;
        if (to > kExit) continue;
        Move m{int8_t(from), int8_t(to), false, false};
        if (to != kExit) {
            if (s.has(0, to)) continue;
            bool opponentThere = isShared(to) && s.has(1, to);
            if (opponentThere && isRosette(to)) continue;
            m.capture = opponentThere;
            m.extraTurn = isRosette(to);
        }
        list.moves[list.size++] = m;
    }
    return list;
}

State apply(const State& s, const Move& m) {
    State t = s;
    if (m.from == 0) {
        --t.waiting[0];
    } else {
        t.board[0] &= ~bit(m.from);
    }
    if (m.to != kExit) t.board[0] |= bit(m.to);
    if (m.capture) {
        t.board[1] &= ~bit(m.to);
        ++t.waiting[1];
    }
    return m.extraTurn ? t : t.flipped();
}

std::string formatSquares(uint16_t board) {
    std::string out;
    for (int sq = 1; sq <= kPathLen; ++sq)
        if (board >> (sq - 1) & 1) out += (out.empty() ? "" : ",") + std::to_string(sq);
    return out.empty() ? "-" : out;
}

bool parseSquares(const std::string& text, uint16_t& board) {
    board = 0;
    if (text == "-" || text.empty()) return true;
    size_t i = 0;
    while (i <= text.size()) {
        size_t j = text.find(',', i);
        if (j == std::string::npos) j = text.size();
        std::string part = text.substr(i, j - i);
        if (part.empty() || part.size() > 2 ||
            part.find_first_not_of("0123456789") != std::string::npos)
            return false;
        int sq = std::stoi(part);
        if (sq < 1 || sq > kPathLen || (board >> (sq - 1) & 1)) return false;
        board |= uint16_t(1u << (sq - 1));
        i = j + 1;
    }
    return true;
}

std::string render(const State& s) {
    // rows[0] = opponent's private row, rows[1] = shared, rows[2] = mover's private row.
    std::string rows[3];
    for (int r = 0; r < 3; ++r) rows[r] = r == 1 ? "........" : "....  ..";
    for (int sq = 1; sq <= kPathLen; ++sq) {
        int c = column(sq);
        if (isShared(sq)) {
            char ch = s.has(0, sq) ? 'X' : s.has(1, sq) ? 'O' : isRosette(sq) ? '*' : '.';
            rows[1][c] = ch;
        } else {
            rows[0][c] = s.has(1, sq) ? 'O' : isRosette(sq) ? '*' : '.';
            rows[2][c] = s.has(0, sq) ? 'X' : isRosette(sq) ? '*' : '.';
        }
    }
    std::ostringstream out;
    out << "O  waiting " << int(s.waiting[1]) << "  finished " << s.finished(1) << '\n';
    for (auto& row : rows) out << "   " << row << '\n';
    out << "X  waiting " << int(s.waiting[0]) << "  finished " << s.finished(0)
        << "  (X to move)\n";
    return out.str();
}

}  // namespace ur
