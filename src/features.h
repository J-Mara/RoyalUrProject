#pragma once

// Human-readable features of a candidate move, for finding teachable heuristics.
// Everything is from the mover's point of view and computable at the board.
//
// "Risk" of a piece on a shared square (5..12 except the safe rosette 8) is the
// probability that the opponent's next roll lets one of their pieces land on it: the
// union over opponent pieces 1..4 squares behind it of P(roll = that distance).
// Opponent pieces on their private squares 1..4 count (they move into the shared row);
// waiting pieces don't (entering only reaches squares 1..4).

#include <array>

#include "ur.h"

namespace ur {

enum Feature {
    kCapture,        // lands on an opponent piece
    kRosette,        // lands on any rosette (extra turn)
    kCentral,        // lands on the central rosette (8)
    kLeaveCentral,   // moves off the central rosette
    kEnter,          // enters a new piece
    kBearOff,        // takes a piece off the board
    kToEndLane,      // moves from the shared row into the private end squares 13..14
    kEntersShared,   // moves from the private start lane (0..4) into the shared row
    kRiskFrom,       // risk of the moving piece where it stands (escaping danger)
    kRiskTo,         // risk of the moving piece where it lands
    kExposure,       // total risk of all my pieces after the move
    kPressure,       // total chance I could hit each opponent piece after the move
    kFromPos,        // square the piece moves from, / 14 (0 = entering)
    kTo4,            // lands on the start-lane rosette (4)
    kTo14,           // lands on the end-lane rosette (14)
    kBehindFrom,     // opponent pieces (incl. waiting) that could ever reach the from-square
    kBehindTo,       // ... that could ever reach the destination (0 if safe there)
    kRace,           // (my progress - opponent's) / 105, progress = sum of squares, 15 per finished piece
    kMyWaiting,      // my pieces waiting to enter (before the move) / 7
    kOppWaiting,     // opponent pieces waiting / 7
    kNumFeatures
};

extern const std::array<const char*, kNumFeatures> kFeatureNames;

using Features = std::array<float, kNumFeatures>;

// Features of move m in s (m must be legal in s).
Features moveFeatures(const State& s, const Move& m);

// Probability that a piece of `side` on path square sq can be hit by the other side's
// next roll (0 for squares that can't be hit).
double riskAt(const State& s, int side, int sq);

}  // namespace ur
