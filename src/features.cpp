#include "features.h"

namespace ur {

const std::array<const char*, kNumFeatures> kFeatureNames = {
    "capture", "rosette", "central", "leave_central", "enter", "bear_off", "to_end_lane",
    "enters_shared", "risk_from", "risk_to", "exposure", "pressure", "from_pos", "to4", "to14", "behind_from", "behind_to",
    "race", "my_waiting", "opp_waiting"};

double riskAt(const State& s, int side, int sq) {
    if (!isShared(sq) || isRosette(sq)) return 0;
    int other = 1 - side;
    int hits = 0;  // weight of rolls that hit, out of kRollTotal
    for (int d = 1; d <= kMaxRoll; ++d) {
        int p = sq - d;  // attacker's path square (same numbering on both sides)
        if (p >= 1 && s.has(other, p)) hits += kRollWeight[d];
    }
    return double(hits) / kRollTotal;
}

namespace {

// Opponent pieces that could ever land on my piece at sq: waiting ones and those on
// squares behind it. Zero where my piece can't be hit.
int behind(const State& s, int sq) {
    if (!isShared(sq) || isRosette(sq)) return 0;
    int n = s.waiting[1];
    for (int p = 1; p < sq; ++p) n += s.has(1, p);
    return n;
}

int progress(const State& s, int side) {
    int p = 15 * s.finished(side);
    for (int sq = 1; sq <= kPathLen; ++sq)
        if (s.has(side, sq)) p += sq;
    return p;
}

}  // namespace

Features moveFeatures(const State& s, const Move& m) {
    Features f{};
    f[kCapture] = m.capture;
    f[kRosette] = m.extraTurn;
    f[kCentral] = m.to == 8;
    f[kLeaveCentral] = m.from == 8;
    f[kEnter] = m.from == 0;
    f[kBearOff] = m.to == kExit;
    f[kToEndLane] = m.from >= 5 && m.from <= 12 && m.to >= 13 && m.to <= 14;
    f[kEntersShared] = m.from <= 4 && m.to >= 5 && m.to <= 12;
    f[kRiskFrom] = m.from >= 1 ? float(riskAt(s, 0, m.from)) : 0.f;

    // Position after the move, still from the mover's side (no flip).
    State t = s;
    if (m.from == 0) --t.waiting[0];
    else t.board[0] &= uint16_t(~(1u << (m.from - 1)));
    if (m.to != kExit) t.board[0] |= uint16_t(1u << (m.to - 1));
    if (m.capture) {
        t.board[1] &= uint16_t(~(1u << (m.to - 1)));
        ++t.waiting[1];
    }
    f[kRiskTo] = m.to != kExit ? float(riskAt(t, 0, m.to)) : 0.f;
    double exposure = 0, pressure = 0;
    for (int sq = 5; sq <= 12; ++sq) {
        if (t.has(0, sq)) exposure += riskAt(t, 0, sq);
        if (t.has(1, sq)) pressure += riskAt(t, 1, sq);
    }
    f[kExposure] = float(exposure);
    f[kPressure] = float(pressure);
    f[kFromPos] = float(m.from) / kPathLen;
    f[kTo4] = m.to == 4;
    f[kTo14] = m.to == 14;
    f[kBehindFrom] = m.from >= 1 ? float(behind(s, m.from)) : 0.f;
    f[kBehindTo] = m.to != kExit ? float(behind(t, m.to)) : 0.f;
    f[kRace] = float(progress(s, 0) - progress(s, 1)) / 105.f;
    f[kMyWaiting] = float(s.waiting[0]) / kPieces;
    f[kOppWaiting] = float(s.waiting[1]) / kPieces;
    return f;
}

}  // namespace ur
