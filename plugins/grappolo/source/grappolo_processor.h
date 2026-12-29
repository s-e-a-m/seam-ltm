//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · grappolo — four or eight microphones matched in a cluster.
//
// FAUST REFERENCE (seam.analyzers.lib): san.leveldiff, san.polarity — quoted
// in grappolo_dsp.h, which ports them.
//
// Giuseppe's method: the microphones close together on one stand, at 1 m from
// a source of pink noise; the gains turned by hand on the preamplifier until
// all of them read the same. The audio passes untouched and nothing is
// corrected here: grappolo says how far each knob has to go.
//
// The audio thread measures and publishes (Matcher). The window's timer reads
// the snapshot and the hub's members; grappolo never registers on the hub.
//──────────────────────────────────────────────────────────────────────────
#pragma once

#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "grappolo_dsp.h"
#include "grappolo_state.h"

#include <atomic>
#include <chrono>

namespace Seam {

class GrappoloProcessor : public Steinberg::Vst::SingleComponentEffect,
                          public VSTGUI::VST3EditorDelegate {
public:
    static Steinberg::FUnknown* createInstance(void*) {
        return (Steinberg::Vst::IAudioProcessor*) new GrappoloProcessor();
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32 symbolicSize) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID id,
                                                     Steinberg::Vst::ParamValue v) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    VSTGUI::CView* PLUGIN_API createCustomView(
        VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& attributes,
        const VSTGUI::IUIDescription* description, VSTGUI::VST3Editor* editor) override;

    // GUI thread.
    // The present reading; empty when no audio has come for a second.
    grappolo::Snapshot latest();
    void requestReset() { matcher_.requestReset(); }
    grappolo::State settings() const;

private:
    void store(Steinberg::Vst::ParamID id, double normalized);

    grappolo::Matcher  matcher_;
    grappolo::Snapshot latest_;                     // GUI thread, with its time
    std::chrono::steady_clock::time_point heardAt_{};
    std::atomic<double> fields_[grappolo::kStateFields] = {{4.0}, {1.0}, {-23.0}, {0.0}};
};

} // namespace Seam
