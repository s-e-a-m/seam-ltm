// SEAM-LTM · grappolo_state — what a project saves. SDK-free.
//
// Doubles, append-only: a new field goes at the end (seam_state.h).
#pragma once
#include <cmath>

namespace Seam { namespace grappolo {

struct State {
    double mics     = 4.0;     // 4 or 8
    double wantHub  = 1.0;     // the target from multipink, or by hand
    double manualDb = -23.0;   // dBFS, -60 .. 0
    double splDbC   = 0.0;     // dB(C) read on the meter, 0 .. 130; 0: not given
};
constexpr int kStateFields = 4;

inline void toFields(const State& s, double* v) {
    v[0] = s.mics; v[1] = s.wantHub; v[2] = s.manualDb; v[3] = s.splDbC;
}
inline State fromFields(const double* v) {
    State s;
    s.mics = v[0]; s.wantHub = v[1]; s.manualDb = v[2]; s.splDbC = v[3];
    return s;
}

inline void sanitize(State& s) {
    const State d;
    auto within = [](double v, double lo, double hi, double fallback) {
        return !std::isfinite(v) ? fallback : v < lo ? lo : v > hi ? hi : v;
    };
    s.mics     = s.mics == 8.0 ? 8.0 : 4.0;
    s.wantHub  = s.wantHub == 0.0 ? 0.0 : 1.0;
    s.manualDb = within(s.manualDb, -60.0, 0.0, d.manualDb);
    s.splDbC   = within(s.splDbC, 0.0, 130.0, d.splDbC);
}

}} // namespace Seam::grappolo
