//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — the generic decoder of the STONE family
// Unique identifier and parameter IDs.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Seam {
// FUID — 24th plugin in the SEAM-LTM suite. Generated once, never change.
// Each word is exactly 8 hex digits (word 3: "BSN\0").
static const Steinberg::FUID BASTONEProcessorUID (0x5E4D0018, 0xA1B2C3D4, 0x42534E00, 0x00000018);

enum BASTONEParams : Steinberg::Vst::ParamID {
    kCut    = 0,   // dipole cut, 100-250 Hz, logarithmic          (automatable)
    kTest   = 1,   // Normal, W, X, Y, Z                            (automatable)
    kBypass = 2,   // FLAT: corrections out at the same level; kIsBypass (automatable)
    kBody   = 3,   // S.T.ONE, S.T.OOGE mk2g                        (not automatable)
    kStone  = 4,   // ?, 1..8: which physical unit                  (not automatable)
    kSubOn  = 5,   // the sub high-pass                             (automatable)
    kSubHz  = 6,   // 40-200 Hz, logarithmic                        (automatable)
    kTap    = 7,   // analyser: Input, Matrix                       (not automatable)
    kFitLo  = 8,   // the fit's lower limit, 20-1000 Hz, logarithmic (not automatable, plan 4)
    kFitHi  = 9,   // the fit's upper limit, 1-20 kHz, logarithmic   (not automatable)
    kRoom   = 10,  // room limit, 0-1000 Hz, linear (0: anechoic)    (not automatable)

    // Piece/room section i, field f: kPieceBase + 5*i + f (automatable).
    kPieceBase = 16
};
enum BASTONEPieceField : int { kPieceOn = 0, kPieceType = 1, kPieceHz = 2, kPieceQ = 3, kPieceGain = 4 };
constexpr int kPieceFields = 5;
inline Steinberg::Vst::ParamID pieceParam(int i, int f) {
    return (Steinberg::Vst::ParamID)(kPieceBase + kPieceFields * i + f);
}
} // namespace Seam
