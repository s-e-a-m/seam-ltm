//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder_hub.h — what a decoder says on the hub
//
// The `decoder` state of the catalogue (spec, Design 1; seam_hub.h,
// SeamHubDecoder): test mode, bypass, the body model, the cut, the ids of the
// applied calibrations, whether the piece/room block and the sub high-pass
// are on. strx hears it; writing it into a saved band table, so a table
// knows which mode the decoder was playing without a note typed by hand,
// is plan 4 (until then the sheet says it, by time).
//
// stoneOfModel carries the body: 1 = S.T.ONE, 2 = S.T.OOGE mk2g (seam_st.h).
// commonId and differenceId stay 0 until the fit applies a `sections`
// proposal (plan 4). Kept out of the processors so the field logic is
// testable without the SDK, as multipink_hub.h.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_hub.h"
#include "seam_st.h"

#include <cstdint>

namespace Seam::decoder {

inline SeamHubState makeDecoderState(uint32_t stoneId, int test, bool bypass, st::Body body,
                                     double cutHz, bool pieceOn, bool subOn, double subHz, double fs,
                                     uint64_t commonId = 0, uint64_t differenceId = 0) {
    SeamHubState s{};   // zeroed: the hub compares field-wise, padding stays deterministic
    s.kind = kSeamHubDecoder;
    s.stoneId = stoneId;
    s.active = 1;
    s.sampleRate = fs;
    SeamHubDecoder& d = s.u.decoder;
    d.test = (uint32_t)test;
    d.bypass = bypass ? 1u : 0u;
    d.stoneOfModel = (uint32_t)(int)body;
    d.cutHz = cutHz;
    d.commonId = commonId;           // the sections proposals applied (plan 4)
    d.differenceId = differenceId;
    d.pieceOn = pieceOn ? 1u : 0u;
    d.subOn = subOn ? 1u : 0u;
    d.subHz = subHz;
    return s;
}

} // namespace Seam::decoder
