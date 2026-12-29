//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · grappolo — class id, parameter ids, custom-view names.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Seam {

static const Steinberg::FUID GrappoloProcessorUID(
    0x5E4D0019, 0xA1B2C3D4, 0x47524150, 0x504F4C4F);   // "GRAP" "POLO"

// None is automatable: they say how the operator is reading, and nothing
// that is heard depends on them.
enum GrappoloParams : Steinberg::Vst::ParamID {
    kGrappoloMics   = 100,   // 4 | 8
    kGrappoloTarget = 101,   // hub | manual
    kGrappoloManual = 102,   // dBFS, -60 .. 0
    kGrappoloMeter  = 103,   // dB(C) beside the cluster, 0 .. 130; 0: not given
};

static const char* kViewGrappoloBoard   = "GrappoloBoard";
static const char* kViewGrappoloButtons = "GrappoloButtons";

} // namespace Seam
