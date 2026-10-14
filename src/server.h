#pragma once

#include <string>

#include "heuristics.h"
#include "solver.h"

namespace ur {

// Serves the practice UI from webDir and a JSON analysis API on 127.0.0.1:port.
// Every class must already be loaded into the solver. Runs until killed.
//
// GET /api/analyze?mine=1,6&theirs=5,9&mw=2&tw=2
//   Position from the mover's point of view (squares as in formatSquares, waiting
//   counts). Returns the mover's win probability and, for each roll, every legal move
//   with its win probability and the resulting position, still from the mover's point
//   of view:
//   {"value":0.51,"rolls":[{"roll":1,"prob":0.25,"moves":[{"from":0,"to":1,
//     "capture":false,"extra":false,"value":0.50,
//     "after":{"mine":"1","theirs":"-","mw":6,"tw":7}}]}, ...]}
//   If a rule card is given, each move also gets "card":{"score":31,"parts":[["land on 8",28],...]}.
int serve(const Solver& solver, int port, const std::string& webDir, const Heuristic* card);

}  // namespace ur
