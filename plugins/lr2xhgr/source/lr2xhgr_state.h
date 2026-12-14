//─────────────────────────────────────────────────────────────────────────────
// SEAM-LTM · LR2XHGR — the state's versions and their migration (issue #21)
//
// The state is eight doubles, the first seven normalized:
//   0 Divergence   1 Yaw   2 Pitch   3 Roll   4 A1   5 A2   6 A3   7 version
//
// Version 1 (until 2026-12) had seven fields and a Divergence of 0–360°.
// Version 2 appends the version field and maps Divergence to 0–180°: the
// inner angle between L and R, 0 coincident at the front, 180 opposite.
// What lay beyond 180° is 360° − d with L and R swapped and a 180° yaw
// (the mirror doctest in tests/lr2xhgr_dsp_test.cpp). A version-1 session
// there loads at 360° − d with 180° added to its yaw, which is exact when
// pitch and roll are 0 (yaw was already applied after the sum in version
// 1); what no state can do is swap the inputs, so L and R must be crossed
// in the host's routing to sound as before. `crossed` says so: a host has
// no channel to show it, so the flag is unused by the processor today and
// the session log carries the note.
//
// The version field is written for a future reader whose meaning changes
// at the same length; today the length alone tells version 1 from 2.
// A version-2 blob opened by an older build reads its first seven fields
// and plays divergence at twice the angle: no downgrade path exists.
//
// Yaw keeps its meaning. Pitch and Roll keep their numbers but now rotate
// the whole scene (before: they raised and twisted each source); that has
// no exact conversion, and such a session needs re-aiming by ear.
//
// SDK-free so the arithmetic is tested (tests/lr2xhgr_state_test.cpp).
//─────────────────────────────────────────────────────────────────────────────

#pragma once

#include <cmath>

namespace Seam { namespace lr2xhgr {

constexpr int    kStateFields  = 8;
constexpr double kStateVersion = 2.0;

struct Migration {
    bool crossed = false; // a v1 divergence beyond 180° was folded
};

// `fieldsRead` is how many doubles the blob held; fields not read keep the
// caller's defaults. Fewer than kStateFields means version 1.
inline Migration migrateState (double v[kStateFields], int fieldsRead)
{
    Migration m;
    if (fieldsRead >= kStateFields)
        return m;
    v[7] = kStateVersion;
    if (fieldsRead < 1)
        return m; // nothing read: the caller's default is already version 2
    double deg = 360.0 * v[0];
    if (deg > 180.0) {
        deg = 360.0 - deg;
        m.crossed = true;
        // + 180° of yaw: yaw is normalized over 360° (−180..+180).
        v[1] = std::fmod(v[1] + 0.5, 1.0);
    }
    v[0] = deg / 180.0;
    return m;
}

}} // namespace Seam::lr2xhgr
