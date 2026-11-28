//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · strx — one reading of a hub members snapshot.
//
// Both the status line and the spectrum need to know which emitter is
// sounding. Two independent walks of the snapshot would be duplicated logic
// that can drift, and — worse — could name different emitters at the same
// instant when more than one is active, so the line would say one thing while
// the spectrum measured another. This is the single reading both use.
//
// Pure and SDK-free, so it can be unit-tested without a host or the dylib.
//──────────────────────────────────────────────────────────────────────────
#pragma once

#include "seam_hub.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace Seam { namespace strx {

// Everything that defines WHAT the sweep emits. Two passes are comparable —
// foldable into one measurement — only if all of these match. stoneId is
// included as defence in depth (a different STONE normally forces a session
// via the no-glide gap already).
struct GlideParams {
    uint32_t stoneId = 0;
    double   levelDb = 0.0, sampleRate = 0.0;
    double   f0 = 0.0, f1 = 0.0, durationSec = 0.0, deltaSec = 0.0;
    uint32_t sweepMode = 0, diracMode = 0;
};
inline bool operator==(const GlideParams& a, const GlideParams& b) {
    return a.stoneId == b.stoneId && a.levelDb == b.levelDb && a.sampleRate == b.sampleRate &&
           a.f0 == b.f0 && a.f1 == b.f1 && a.durationSec == b.durationSec &&
           a.deltaSec == b.deltaSec && a.sweepMode == b.sweepMode && a.diracMode == b.diracMode;
}
inline bool operator!=(const GlideParams& a, const GlideParams& b) { return !(a == b); }

struct HubDigest {
    bool        available   = false;  // the dylib loaded and the version matched
    int32_t     count       = 0;      // emitters (pink/glide states) in the snapshot
    int32_t     firstActive = -1;     // index of the sounding emitter, or -1
    int32_t     activeCount = 0;      // how many are sounding (>1 = method violated)
    int32_t     idleCount   = 0;      // registered but silent
    bool        glide       = false;  // the FIRST ACTIVE record is a sweep
    uint64_t    passCounter = 0;      // that sweep's pass number (0 when not glide)
    GlideParams params;                 // that sweep's generation params (meaningful only when glide)
};

// `recs` may be null when n is 0. `available` comes from the client.
// Only members with a state of kind pink or glide are emitters: a decoder
// state, or a member that has published nothing, is never counted.
// `firstActive` indexes `recs`.
inline HubDigest digest(const SeamHubMember* recs, int32_t n, bool available) {
    HubDigest d;
    d.available = available;
    if (!available || !recs || n <= 0) return d;
    auto emitter = [](const SeamHubMember& m) {
        return m.hasState && (m.state.kind == (uint32_t)kSeamHubPink ||
                              m.state.kind == (uint32_t)kSeamHubGlide);
    };
    for (int32_t i = 0; i < n; ++i) {
        if (!emitter(recs[i])) continue;
        ++d.count;
        if (!recs[i].state.active) { ++d.idleCount; continue; }
        if (d.firstActive < 0) d.firstActive = i;
        ++d.activeCount;
    }
    if (d.firstActive >= 0 && recs[d.firstActive].state.kind == (uint32_t)kSeamHubGlide) {
        d.glide = true;
        const SeamHubState& r = recs[d.firstActive].state;
        d.passCounter = r.u.glide.passCounter;
        d.params.stoneId     = r.stoneId;
        d.params.levelDb     = r.levelDb;
        d.params.sampleRate  = r.sampleRate;
        d.params.f0          = r.u.glide.f0;
        d.params.f1          = r.u.glide.f1;
        d.params.durationSec = r.u.glide.durationSec;
        d.params.deltaSec    = r.u.glide.deltaSec;
        d.params.sweepMode   = r.u.glide.sweepMode;
        d.params.diracMode   = r.u.glide.diracMode;
    }
    return d;
}

// Classifies what a NEW bus reading means for the measurement:
//   SessionStart — first pass after a no-glide state, OR a generation
//                  parameter changed mid-run: a new measurement session
//                  begins, the previous accumulation must go.
//   PassBoundary — passCounter advanced within a session with unchanged
//                  parameters: the previous pass completed and can fold
//                  into the accumulation.
//   None         — nothing changed (same pass re-polled, idle, or pink).
// `lastPass` and `lastParams` are in/out state owned by the caller (one
// instance per watch).
//
// Keying the decision on `passCounter` ALONE is the bug the sentinel fixes:
// `passCounter` is per-emitter-instance and starts at 1 on that instance's
// first pass (GlideTransport::beginPass() increments before a pass sounds —
// see ltglide_dsp.h), so STONE 1's pass 1 and STONE 2's pass 1 are the same
// number. Resetting `lastPass` to 0 whenever no glide is sounding closes that
// gap: 0 can never collide with a real pass number (an ACTIVE glide always
// has passCounter >= 1), and there is always a moment with no glide active
// between two different STONEs being measured one at a time. That same
// sentinel is what distinguishes SessionStart (lastPass == 0: we came from a
// no-glide state) from PassBoundary (a loop advancing within one session,
// where `active` never drops and the sentinel never clears).
//
// The `lastParams` sentinel closes a second gap, reported by GS from in-host
// use: MIN over passes is only meaningful over identical stimuli. Changing
// ltglide's Level (or any other generation parameter) mid-LOOP does not drop
// `active` and does not touch `passCounter`'s continuity, so the pass-only
// check would fold a pass measured at the new level into an accumulation
// built at the old one, poisoning it forever (MIN keeps whatever it sees
// once, in either direction). A run is "one continuous LOOP with unchanged
// generation parameters", so any parameter change is itself a session
// boundary, checked before the passCounter comparison.
enum class HoldAction { None, SessionStart, PassBoundary };

inline HoldAction holdAction(const HubDigest& d, uint64_t& lastPass, GlideParams& lastParams) {
    if (!d.glide) {
        lastPass = 0;
        return HoldAction::None;
    }
    if (lastPass == 0) {
        lastPass = d.passCounter;
        lastParams = d.params;
        return HoldAction::SessionStart;
    }
    if (d.params != lastParams) {
        lastPass = d.passCounter;
        lastParams = d.params;
        return HoldAction::SessionStart;
    }
    if (d.passCounter != lastPass) {
        lastPass = d.passCounter;
        return HoldAction::PassBoundary;
    }
    return HoldAction::None;
}

// TRUE exactly on the poll where a non-glide emitter becomes the active one
// (pink takeover). The measurement session it interrupts is over for good —
// GS's "last measure wins" rule — so the watch clears the accumulation via
// the session epoch. `lastNonGlideActive` is caller-owned edge state.
inline bool pinkTakeover(const HubDigest& d, bool& lastNonGlideActive) {
    const bool nowActive = d.available && d.firstActive >= 0 && !d.glide;
    const bool edge = nowActive && !lastNonGlideActive;
    lastNonGlideActive = nowActive;
    return edge;
}


// ── the decoder a table carries (plan 4 of the hub) ─────────────────────────
// The spec (Design 1) has a band table carry the `decoder` state it was
// measured under. Which decoder: the first member, in the hub's order, with
// an active decoder state whose STONE is the table's or undeclared (any, when
// the table's is undeclared), the same rule as the hub's `heard()`.
inline const SeamHubMember* decoderFor(const SeamHubMember* recs, int32_t n, uint32_t stoneId) {
    if (!recs) return nullptr;
    for (int32_t i = 0; i < n; ++i) {
        const SeamHubMember& m = recs[i];
        if (!m.hasState || m.state.kind != (uint32_t)kSeamHubDecoder || !m.state.active) continue;
        if (stoneId == 0 || m.state.stoneId == 0 || m.state.stoneId == stoneId) return &m;
    }
    return nullptr;
}

// What makes the band averages restart: the member itself and every field of
// its decoder state that changes what reaches the microphones. FNV-1a over
// the fields; never 0, which means "no decoder".
inline uint64_t decoderKey(const SeamHubMember* m) {
    if (!m) return 0;
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](const void* p, size_t n) {
        const unsigned char* b = (const unsigned char*)p;
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    };
    const SeamHubDecoder& d = m->state.u.decoder;
    mix(&m->member, sizeof m->member); mix(&m->epoch, sizeof m->epoch);
    mix(&d.test, sizeof d.test); mix(&d.bypass, sizeof d.bypass); mix(&d.stoneOfModel, sizeof d.stoneOfModel);
    mix(&d.cutHz, sizeof d.cutHz); mix(&d.commonId, sizeof d.commonId); mix(&d.differenceId, sizeof d.differenceId);
    mix(&d.pieceOn, sizeof d.pieceOn); mix(&d.subOn, sizeof d.subOn); mix(&d.subHz, sizeof d.subHz);
    return h ? h : 1;
}

// Whether the band averages must restart: the decoder a table would carry
// (decoderFor, for the sounding emitter's STONE) changed state, appeared or
// left. The first sighting is not a change: the averages started with it.
// Fed from a timer that runs whether strx's window is open or not
// (strx_processor.cpp), so a change made before the window is first opened
// still restarts them (final review of plan 4). GUI thread.
class DecoderWatch {
public:
    bool update(const SeamHubMember* recs, int32_t n, uint32_t stoneId) {
        const uint64_t key = decoderKey(decoderFor(recs, n, stoneId));
        const bool restart = primed_ && key != last_;
        last_ = key;
        primed_ = true;
        return restart;
    }
private:
    uint64_t last_ = 0;
    bool primed_ = false;
};

// The `decoder:` line of a saved table.
inline std::string decoderLine(const SeamHubMember* m) {
    if (!m) return "none on the hub";
    const SeamHubDecoder& d = m->state.u.decoder;
    static const char kTest[5] = {'N', 'W', 'X', 'Y', 'Z'};
    char sub[32];
    if (d.subOn) std::snprintf(sub, sizeof sub, "sub on %.0f Hz", d.subHz);
    else std::snprintf(sub, sizeof sub, "sub off");
    char name[SEAM_HUB_NAME_LEN + 1] = {};
    std::memcpy(name, m->name, SEAM_HUB_NAME_LEN);
    char line[256];
    std::snprintf(line, sizeof line,
                  "%s#%u - test %c - cut %.0f Hz - bypass %s - model %u - %s - piece %s - common %llu - difference %llu",
                  name, (unsigned)m->instance, d.test <= 4 ? kTest[d.test] : '?', d.cutHz, d.bypass ? "on" : "off",
                  (unsigned)d.stoneOfModel, sub, d.pieceOn ? "on" : "off",
                  (unsigned long long)d.commonId, (unsigned long long)d.differenceId);
    return line;
}

}} // namespace Seam::strx
