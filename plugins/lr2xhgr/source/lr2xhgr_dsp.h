//─────────────────────────────────────────────────────────────────────────────
// SEAM-LTM · LR2XHGR — Stereo → AmbiX (Haar) post-decomposition mix
//
// FAUST REFERENCE (seam.ambisonics.lib):
//   lr2xhgr(divergence, g1, g2, g3) =
//       par(i, 2, m2xhgr(g1, g2, g3)) :
//       rotateYPR(divergence, 0, 0),
//       rotateYPR(0 - divergence, 0, 0)
//       :> si.bus(4);
//   and the plugin:  lr2xhgr(divergence, g1, g2, g3) : rotateYPR(yaw, pitch, roll)
//
// The two Haar banks receive the SAME three gains — the shared-trim rule.
// Yaw, pitch and roll rotate the whole scene, once, after the sum (issue
// #21): pitch tilts the stage, roll banks it. Until 2026-12 pitch and roll
// acted on each channel before the divergence, which raised both sources
// symmetrically and twisted each Haar pattern instead.
//─────────────────────────────────────────────────────────────────────────────

#pragma once

#include "seam_rotation.h"

namespace Seam { namespace lr2xhgr {

// la/ra are the two banks' Haar outputs (A0..A3). `divergence` is the
// HALF-angle in radians: L is turned by +divergence, R by -divergence.
template <typename T>
inline void mix (T divergence, T g1, T g2, T g3,
                 const T la[4], const T ra[4], T out[4])
{
    T l0, l1, l2, l3, r0, r1, r2, r3;
    // Same g1,g2,g3 to both banks — gains before the divergence rotation.
    gainRotateYPR (g1, g2, g3,  divergence, T(0), T(0),
                   la[0], la[1], la[2], la[3], l0, l1, l2, l3);
    gainRotateYPR (g1, g2, g3, T(0) - divergence, T(0), T(0),
                   ra[0], ra[1], ra[2], ra[3], r0, r1, r2, r3);
    out[0] = l0 + r0; out[1] = l1 + r1; out[2] = l2 + r2; out[3] = l3 + r3;
}

// The plugin's path: the mix, then the scene rotation.
template <typename T>
inline void mixRotate (T divergence, T yaw, T pitch, T roll,
                       T g1, T g2, T g3,
                       const T la[4], const T ra[4], T out[4])
{
    T s[4];
    mix (divergence, g1, g2, g3, la, ra, s);
    rotateYPR (yaw, pitch, roll, s[0], s[1], s[2], s[3],
               out[0], out[1], out[2], out[3]);
}

}} // namespace Seam::lr2xhgr
