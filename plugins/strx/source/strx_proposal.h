//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · strx — the band table strx proposes on the hub (plan 4)
//
// PROPOSE (strx_savebutton.h) posts the table on screen as a `band-table`
// proposal (spec, Design 1 and 5): the 31 ISO 266 bands with comp_db,
// level_db and settled; sample rate, integration, bands measurable, the
// source as text; the source level and kind read from the emitter's state
// (multipink's slot count tells a decorrelated D from a correlated Normal);
// and the decoder state seen at save time, so the receiver knows which mode
// the table was measured in without a note typed by hand. GUI thread only.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_hub.h"
#include "strx_bands.h"
#include "strx_dsp.h"

#include <cstring>
#include <string>

namespace Seam { namespace strx {

inline SeamHubBandTable makeBandTable(const AnalysisFrame& fr, double fs, const std::string& source,
                                      const SeamHubState* emitter, const SeamHubMember* decoder) {
    SeamHubBandTable t;
    std::memset(&t, 0, sizeof t);
    const int n = fr.bandCount < 0 ? 0 : fr.bandCount > SEAM_HUB_BANDS ? SEAM_HUB_BANDS : fr.bandCount;
    t.bandCount = n;
    t.integrationSec = fr.bandSeconds;
    t.sampleRate = fs;
    for (int i = 0; i < n; ++i)
        t.bands[i] = {bandFc(i), fr.bandComp[i], fr.bandLevel[i], fr.bandSettle[i]};
    if (emitter) {
        t.emitterKind = emitter->kind;
        t.sourceLevelDb = emitter->levelDb;
        t.emitterSlots = emitter->kind == (uint32_t)kSeamHubPink ? emitter->u.pink.slotCount : 0;
    }
    std::strncpy(t.source, source.c_str(), sizeof t.source - 1);
    if (decoder) {
        t.hasDecoder = 1;
        t.decoder = decoder->state.u.decoder;
    }
    return t;
}

// Whether a table is worth proposing, for PROPOSE's border (red, then green:
// Giuseppe, 2026-11-30): a pink field is sounding, and every measured band
// from kReadyFromHz up has had its three time constants. Below it the fit
// does not read (BASTONE's Fit Low starts at 63 Hz), and the 20 Hz band
// alone would hold the light back half a minute. Only a light: PROPOSE
// still works while it is red.
constexpr double kReadyFromHz = 63.0;

inline bool readyToPropose(const AnalysisFrame& fr, bool pinkLive) {
    if (!pinkLive || fr.bandCount <= 0) return false;
    const int n = fr.bandCount < kNumBands ? fr.bandCount : kNumBands;
    for (int i = 0; i < n; ++i)
        if (bandFc(i) >= kReadyFromHz * 0.99 && fr.bandSettle[i] < 1.0f) return false;
    return true;
}

}} // namespace Seam::strx
