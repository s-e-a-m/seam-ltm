// SEAM-LTM · grappolo_view — what the window says, without a window.
//
// Pure functions from a Snapshot and the hub's members to the target, the
// lights, the polarity and the words. No VSTGUI, no hub call: the caller
// brings the members it read.
#pragma once
#include "grappolo_dsp.h"
#include "seam_hub.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace Seam { namespace grappolo {

constexpr double kTargetTolDb = 0.5;   // microphone 1 against the target
constexpr double kMatchTolDb  = 0.2;   // the others against microphone 1
constexpr double kClearCorr   = 0.5;   // below it the polarity is not said

enum class Origin { Hub, ManualChosen, ManualNoEmitter, ManualDisagree };
struct Target { double db; Origin origin; std::string text; };

// The level multipink publishes, Reference plus Trim, when one is sounding;
// otherwise the number set by hand, saying why.
inline Target resolveTarget(bool wantHub, double manualDb, const SeamHubMember* m, int n) {
    if (!wantHub) return {manualDb, Origin::ManualChosen, "manual"};
    const SeamHubMember* found = nullptr;
    for (int i = 0; i < n; ++i) {
        if (!m[i].hasState || m[i].state.kind != kSeamHubPink || !m[i].state.active) continue;
        if (!found)
            found = &m[i];
        else if (std::fabs(m[i].state.levelDb - found->state.levelDb) > 0.05)
            return {manualDb, Origin::ManualDisagree, "manual: multipinks disagree"};
    }
    if (!found) return {manualDb, Origin::ManualNoEmitter, "manual: no multipink sounding"};
    char text[SEAM_HUB_NAME_LEN + 16];
    std::snprintf(text, sizeof text, "%.*s#%u", (int)SEAM_HUB_NAME_LEN, found->name,
                  (unsigned)found->instance);
    return {found->state.levelDb, Origin::Hub, text};
}

enum class Light { Off, Wait, Up, Down, Good };        // Up: turn the gain up
enum class Polarity { Unknown, Same, Inverted };
struct Cell {
    std::string number, note;
    Light light = Light::Off;
    Polarity polarity = Polarity::Unknown;
};
struct Board { Cell cell[kMaxMics]; int count = 0; };

// To a tenth, and never -0.0.
inline double tenth(double v) {
    const double r = std::round(v * 10.0) / 10.0;
    return r == 0.0 ? 0.0 : r;
}

// The light judges the number that is shown, so the two cannot disagree.
inline Light judge(double deviationDb, double tolDb) {
    const double d = tenth(deviationDb);
    return std::fabs(d) <= tolDb + 1e-9 ? Light::Good : d > 0.0 ? Light::Down : Light::Up;
}

inline Board makeBoard(const Snapshot& s, int mics, double targetDb) {
    Board b;
    b.count = mics < 0 ? 0 : mics > kMaxMics ? kMaxMics : mics;
    if (!(s.seconds > 0.0)) return b;                      // no audio yet
    const bool settled = s.seconds >= kSettleSec;
    auto usable = [&](int c) { return s.mic[c].present && !s.mic[c].silent && !s.mic[c].clipped; };

    // The sign of each against microphone 1. When most of the others are
    // opposite to it, the inverted one is microphone 1.
    int known = 0, opposite = 0;
    auto clear = [&](int c) {
        return settled && usable(0) && usable(c) && std::fabs(s.mic[c].corr) > kClearCorr;
    };
    for (int c = 1; c < b.count; ++c)
        if (clear(c)) { ++known; opposite += s.mic[c].corr < 0.0; }
    const bool firstInverted = 2 * opposite > known;

    for (int c = 0; c < b.count; ++c) {
        const MicReading& m = s.mic[c];
        Cell& cell = b.cell[c];
        if (!m.present)          { cell.note = "no channel";   continue; }
        if (m.silent)            { cell.note = "no signal";    continue; }
        if (m.clipped)           { cell.note = "CLIP";         continue; }
        if (c > 0 && !usable(0)) { cell.note = "no ref"; continue; }

        char text[16];
        const double shown = tenth(c == 0 ? m.levelDb : m.diffDb);
        std::snprintf(text, sizeof text, c == 0 || shown == 0.0 ? "%.1f" : "%+.1f", shown);
        cell.number = text;
        cell.light = !settled ? Light::Wait
                   : c == 0   ? judge(m.levelDb - targetDb, kTargetTolDb)
                              : judge(m.diffDb, kMatchTolDb);

        if (c == 0 ? known > 0 : clear(c)) {
            const bool inverted = c == 0 ? firstInverted : (m.corr < 0.0) != firstInverted;
            cell.polarity = inverted ? Polarity::Inverted : Polarity::Same;
            if (inverted) cell.note = "INVERTED";
        }
    }
    return b;
}

// Until the readings count, what the operator is waiting for.
inline std::string progressText(double seconds) {
    if (!(seconds > 0.0)) return "waiting for audio";
    if (seconds >= kSettleSec) return {};
    char text[48];
    std::snprintf(text, sizeof text, "reading %d of %d s", (int)seconds, (int)kSettleSec);
    return text;
}

// With the sound level read beside the cluster: the loudest the chain takes.
inline std::string fullScaleText(double targetDb, double splDbC) {
    if (!(splDbC > 0.0)) return {};
    char text[48];
    std::snprintf(text, sizeof text, "0 dBFS = %g dB(C)", tenth(splDbC - targetDb));
    return text;
}

}} // namespace Seam::grappolo
