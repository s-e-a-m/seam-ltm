//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — the generic decoder of the STONE family
//
// FAUST REFERENCE (seam.st.lib):
//   stt.bastone(body, fc, test, bypass, diff, common, piece, subon, subhz)
//   (the chain and its port are in plugins/_common/seam_decoder.h)
//
// A first-order AmbiX (ACN: W, Y, Z, X) decoder to the four faces of a STONE
// body (LFU, RFD, RBU, LBD): BASTOOGE's chain (a bell and an all-pass on W, a
// Linkwitz-Riley high-pass on the dipoles, the BAMODULEX matrix) with a body
// model to choose, and the blocks of the shared engine after it:
//
//   - Body: S.T.ONE (f1 = 344 Hz, the measurement by modes of 2026-11-19) or
//     S.T.OOGE mk2g (f1 = 359.3 Hz, 2026-11-18), so S.T.OOGE can be measured
//     through BASTONE too (seam_st.h);
//   - the difference block (on W) and the common block (on the faces): the
//     calibration, state only, applied by the operator's gesture. In this
//     edition nothing fills them yet: the fit arrives with plan 4 of the hub;
//   - the piece/room parametric: eight sections by hand, automatable;
//   - the sub high-pass: LR4, 40-200 Hz, off by default;
//   - the analyser of W, X, Y, Z on strx's bands, at the input or where the
//     matrix receives them, running only while the window is open.
//
// The hub: BASTONE registers as `bastone`, says `decoder`, hears nothing yet
// (plan 4 adds band tables). Without the dylib it decodes the same and says
// HUB UNAVAILABLE. Nothing it could hear changes its sound.
//
// State: 178 little-endian doubles, append-only (bastone_state.h).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "pluginterfaces/vst/ivstplugview.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "bastone_state.h"
#include "seam_decoder.h"
#include "seam_decoder_readout.h"

#include <atomic>
#include <cstdint>

namespace Seam {

class BASTONEProcessor : public Steinberg::Vst::SingleComponentEffect,
                         public VSTGUI::VST3EditorDelegate {
public:
    BASTONEProcessor();

    static Steinberg::FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new BASTONEProcessor);
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API terminate() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32 s) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream*) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream*) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* in, Steinberg::int32 numIn,
        Steinberg::Vst::SpeakerArrangement* out, Steinberg::int32 numOut) SMTG_OVERRIDE;

    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) SMTG_OVERRIDE;

    VSTGUI::CView* PLUGIN_API createCustomView(
        VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& attributes,
        const VSTGUI::IUIDescription* description, VSTGUI::VST3Editor* editor) override;

private:
    void readParameterChanges(Steinberg::Vst::ProcessData& data);
    void applyParams();          // box_ -> engine_, on the audio thread or at activation
    void takeCalibration();      // mailbox_ -> engine_, when a new pair arrived
    void publishHub();
    void syncParamsFromBox();    // UI thread, after setState

    decoder::Engine     engine_;
    bastone::ParamBox   box_;
    bastone::CalMailbox mailbox_;
    // UI thread: what the difference block was fitted from (plan 4), saved
    // with the state so a moved cut or body can refit it without remeasuring.
    bastone::FitData fitData_;
    decoder::Readout    readout_;
    decoder::Levels     levels_;
    std::atomic<bool>   analyserWanted_{false};   // the analyser view is open
    int64_t             sinceLevels_ = 0;

    int32_t  hubHandle_ = -1;    // SEAM_HUB_NO_HANDLE
    uint32_t hubInstance_ = 0;
};

} // namespace Seam
