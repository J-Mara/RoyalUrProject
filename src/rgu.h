#pragma once

// Import of RoyalUr.net's published lookup tables (".rgu", github.com/RoyalUr/RoyalUr-Java),
// used only to cross-check our solution.
//
// File: "RGU", version byte (0), int32 BE JSON-header length, JSON header, int32 BE map
// count, int32 BE size of each map, then all keys (uint32 BE, sorted), then all values
// (here f64 BE: light's win probability in percent, light to move).
//
// Finkel key (31 bits): darkSafe | war << 6 | lightSafe << 19 | darkWaiting << 25 |
// lightWaiting << 28. Safe-lane bit i = board tile y in {0,1,2,3,6,7}[i] of that side's
// column, i.e. path squares 4,3,2,1,14,13. war = rank of the middle column (path squares
// 5..12, square 5 in the highest 2 bits; 0 empty, 1 dark, 2 light) in their enumeration
// of middle-column states with at most 7 pieces per side.
// Light = the player to move (our side 0), dark = side 1.

#include <string>

#include "index.h"

namespace ur {

// Writes values_X_Y.bin files in outDir (our format) holding the table's values (as
// probabilities) for every one of our states. Returns nonzero on any missing state.
int importRgu(const Indexer& ix, const std::string& rguPath, const std::string& outDir);

// The table key of a position (exposed for tests).
uint32_t rguKey(const State& s);

}  // namespace ur
