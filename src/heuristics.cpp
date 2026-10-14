#include "heuristics.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>

#include "features.h"
#include "sim.h"

namespace ur {

int writeDataset(const Solver& solver, long games, double t, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    std::ofstream names(path + ".names");
    if (!out || !names) {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        return 1;
    }
    names << "decision\nloss\nroll\nmoves\n";
    for (const char* n : kFeatureNames) names << n << '\n';

    std::mt19937_64 rng(11);
    std::discrete_distribution<int> dice(kRollWeight.begin(), kRollWeight.end());
    long decision = 0, rows = 0;
    std::vector<float> row(4 + kNumFeatures);
    for (long g = 0; g < games; ++g) {
        State s;
        while (!s.gameOver()) {
            int roll = dice(rng);
            MoveList list = legalMoves(s, roll);
            if (list.empty()) {
                s = pass(s);
                continue;
            }
            if (list.size > 1) {
                double v[kPieces], top = -1;
                for (int i = 0; i < list.size; ++i) top = std::max(top, v[i] = solver.moveValue(s, list[i]));
                for (int i = 0; i < list.size; ++i) {
                    Features f = moveFeatures(s, list[i]);
                    row[0] = float(decision);
                    row[1] = float((top - v[i]) * 100);
                    row[2] = float(roll);
                    row[3] = float(list.size);
                    for (int k = 0; k < kNumFeatures; ++k) row[4 + k] = f[k];
                    out.write(reinterpret_cast<const char*>(row.data()), std::streamsize(row.size() * sizeof(float)));
                    ++rows;
                }
                ++decision;
            }
            s = apply(s, list[chooseSoftmax(solver, s, list, t, rng)]);
        }
    }
    std::printf("wrote %ld decisions (%ld move rows, %zu columns) to %s\n", decision, rows, row.size(),
                path.c_str());
    return 0;
}

namespace {

int featureIndex(const std::string& name) {
    for (int k = 0; k < kNumFeatures; ++k)
        if (name == kFeatureNames[size_t(k)]) return k;
    return -1;
}

int pickByPoints(const State& s, const MoveList& list, const Heuristic& h) {
    int best = 0;
    double bestScore = -1e300;
    for (int i = 0; i < list.size; ++i) {
        Features f = moveFeatures(s, list[i]);
        double score = 1e-6 * list[i].from;  // tie-break: most advanced piece
        for (const HeuristicTerm& t : h) {
            if ((t.fromEq >= 0 && list[i].from != t.fromEq) || (t.toEq >= 0 && list[i].to != t.toEq)) continue;
            double v = t.weight;
            for (int k : t.features) v *= f[size_t(k)];
            score += v;
        }
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

// Readable description of one factor of a term, given the move's feature values.
std::string describePart(int feature, const Features& f) {
    auto n = [](double v) { return std::to_string(int(std::lround(v))); };
    switch (feature) {
        case kCapture: return "capture";
        case kLeaveCentral: return "leave 8";
        case kRosette: return "rosette";
        case kEnter: return "enter";
        case kBearOff: return "bear off";
        case kOppWaiting: return n(f[kOppWaiting] * kPieces) + " of theirs waiting";
        case kMyWaiting: return n(f[kMyWaiting] * kPieces) + " of yours waiting";
        case kRiskTo: return "risk " + n(f[kRiskTo] * kRollTotal) + "/16 where you land";
        case kRiskFrom: return "risk " + n(f[kRiskFrom] * kRollTotal) + "/16 where it stands";
        case kPressure: return "pressure " + n(f[kPressure] * kRollTotal) + "/16";
        case kExposure: return "exposure " + n(f[kExposure] * kRollTotal) + "/16";
        case kBehindTo: return n(f[kBehindTo]) + " of theirs behind where you land";
        case kBehindFrom: return n(f[kBehindFrom]) + " of theirs behind it now";
        default: {
            char buf[64];
            std::snprintf(buf, sizeof buf, "%s=%.2f", kFeatureNames[size_t(feature)], double(f[size_t(feature)]));
            return buf;
        }
    }
}

}  // namespace

double explainMove(const Heuristic& h, const State& s, const Move& m, std::vector<ScorePart>& parts) {
    parts.clear();
    Features f = moveFeatures(s, m);
    double total = 0;
    for (const HeuristicTerm& t : h) {
        if ((t.fromEq >= 0 && m.from != t.fromEq) || (t.toEq >= 0 && m.to != t.toEq)) continue;
        double v = t.weight;
        for (int k : t.features) v *= f[size_t(k)];
        if (std::fabs(v) < 1e-9) continue;
        std::string label;
        auto add = [&](const std::string& piece) { label += (label.empty() ? "" : ", ") + piece; };
        if (t.toEq >= 0) add(t.toEq == kExit ? "bear off" : "land on " + std::to_string(t.toEq));
        if (t.fromEq >= 0) add(t.fromEq == 0 ? "enter a piece" : "move off " + std::to_string(t.fromEq));
        for (int k : t.features) add(describePart(k, f));
        parts.push_back({label, v});
        total += v;
    }
    return total;
}

Heuristic heuristicFromWeights(const std::vector<double>& weights) {
    Heuristic h;
    for (int k = 0; k < kNumFeatures && k < int(weights.size()); ++k)
        if (weights[size_t(k)] != 0) h.push_back({weights[size_t(k)], {k}});
    return h;
}

bool loadHeuristic(const std::string& path, Heuristic& h, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        error = "cannot read " + path;
        return false;
    }
    std::string line;
    for (int n = 1; std::getline(in, line); ++n) {
        size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos || line[start] == '#') continue;
        std::istringstream ss(line);
        double w;
        std::string term;
        if (!(ss >> w >> term)) {
            error = path + ":" + std::to_string(n) + ": expected 'weight term'";
            return false;
        }
        HeuristicTerm t{w, {}};
        std::istringstream parts(term);
        for (std::string part; std::getline(parts, part, '*');) {
            int k = featureIndex(part);
            if (k >= 0) {
                t.features.push_back(k);
            } else if (part.rfind("from=", 0) == 0) {
                t.fromEq = std::atoi(part.c_str() + 5);
            } else if (part.rfind("to=", 0) == 0) {
                t.toEq = std::atoi(part.c_str() + 3);
            } else {
                error = path + ":" + std::to_string(n) + ": unknown part '" + part + "' in '" + term + "'";
                return false;
            }
        }
        h.push_back(t);
    }
    return true;
}

int evaluateHeuristic(const Solver& solver, long games, const Heuristic& h) {
    std::mt19937_64 rng(5);
    std::discrete_distribution<int> dice(kRollWeight.begin(), kRollWeight.end());
    double lossSum = 0;
    long decisions = 0, best = 0, wins = 0;
    for (long g = 0; g < games; ++g) {
        State s;
        bool testedToMove = g % 2 == 0;
        while (!s.gameOver()) {
            int roll = dice(rng);
            MoveList list = legalMoves(s, roll);
            if (list.empty()) {
                s = pass(s);
                testedToMove = !testedToMove;
                continue;
            }
            int pick;
            if (!testedToMove) {
                pick = solver.bestMove(s, roll);
            } else {
                pick = pickByPoints(s, list, h);
                if (list.size > 1) {
                    double top = -1;
                    for (const Move& m : list) top = std::max(top, solver.moveValue(s, m));
                    double loss = (top - solver.moveValue(s, list[pick])) * 100;
                    lossSum += loss;
                    best += loss <= 1e-7;
                    ++decisions;
                }
            }
            const Move& m = list[pick];
            s = apply(s, m);
            if (!m.extraTurn) testedToMove = !testedToMove;
        }
        wins += !testedToMove;
    }
    double avg = lossSum / double(decisions);
    std::printf("avg loss %.4f pts  best %.1f%%  accuracy %.1f  wins vs optimal %.1f%%  (%ld decisions)\n",
                avg, 100.0 * double(best) / double(decisions), 100 * std::exp(-avg / 0.4),
                100.0 * double(wins) / double(games), decisions);
    return 0;
}

}  // namespace ur
