//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · abmodulex — Implementation
//──────────────────────────────────────────────────────────────────────────
#include "abmodulex_processor.h"
#include "abmodulex_ids.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioprocessoralgo.h"
#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "seam_editor.h"
#include <cstring>

namespace Seam {
using namespace Steinberg;
using namespace Steinberg::Vst;

ABMODULEXProcessor::ABMODULEXProcessor() {}

tresult PLUGIN_API ABMODULEXProcessor::initialize(FUnknown* context) {
    tresult r = SingleComponentEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput (STR16("A-format In"), SpeakerArr::kAmbi1stOrderACN);
    addAudioOutput(STR16("AmbiX Out"),   SpeakerArr::kAmbi1stOrderACN);

    // How the microphone is mounted: the upright tetrahedron or its dual.
    auto* tetra = new StringListParameter(STR16("Tetrahedron"), kParamTetrahedron);
    tetra->appendString(STR16("LFU RFD RBU LBD"));
    tetra->appendString(STR16("LFD RFU RBD LBU"));
    parameters.addParameter(tetra);
    return kResultOk;
}

tresult PLUGIN_API ABMODULEXProcessor::setActive(TBool state) {
    if (state) {
        encoder_.prepare(processSetup.sampleRate);
        encoder_.setDual(box_.dual());   // the recalled menu...
        encoder_.reset();                // ...without a glide at activation
    }
    return SingleComponentEffect::setActive(state);
}

tresult PLUGIN_API ABMODULEXProcessor::terminate() {
    return SingleComponentEffect::terminate();
}

tresult PLUGIN_API ABMODULEXProcessor::process(ProcessData& data) {
    if (auto* changes = data.inputParameterChanges) {
        for (int32 i = 0; i < changes->getParameterCount(); ++i) {
            IParamValueQueue* q = changes->getParameterData(i);
            if (!q || q->getParameterId() != kParamTetrahedron) continue;
            // The last point of the block, applied at its start (suite convention).
            int32 off; ParamValue v;
            const int32 np = q->getPointCount();
            if (np > 0 && q->getPoint(np - 1, off, v) == kResultOk) box_.store(v);
        }
    }
    encoder_.setDual(box_.dual());

    if (data.numInputs == 0 || data.numOutputs == 0) return kResultOk;

    int32 numCh = data.inputs[0].numChannels;
    uint32 bytes = getSampleFramesSizeInBytes(processSetup, data.numSamples);
    void** in  = getChannelBuffersPointer(processSetup, data.inputs[0]);
    void** out = getChannelBuffersPointer(processSetup, data.outputs[0]);

    if (data.inputs[0].silenceFlags == getChannelMask(data.inputs[0].numChannels)) {
        data.outputs[0].silenceFlags = data.inputs[0].silenceFlags;
        for (int32 i = 0; i < numCh; ++i)
            if (in[i] != out[i]) memset(out[i], 0, bytes);
        return kResultOk;
    }
    data.outputs[0].silenceFlags = 0;

    if (numCh < 4) {
        for (int32 i = 0; i < numCh; ++i)
            if (in[i] != out[i]) memcpy(out[i], in[i], bytes);
        return kResultOk;
    }

    // In place is safe: each sample's four inputs are read before its outputs are written.
    if (data.symbolicSampleSize == kSample32)
        encoder_.process(reinterpret_cast<Sample32**>(in), reinterpret_cast<Sample32**>(out), data.numSamples);
    else
        encoder_.process(reinterpret_cast<Sample64**>(in), reinterpret_cast<Sample64**>(out), data.numSamples);
    return kResultOk;
}

tresult PLUGIN_API ABMODULEXProcessor::canProcessSampleSize(int32 s) {
    return (s == kSample32 || s == kSample64) ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API ABMODULEXProcessor::setState(IBStream* state) {
    if (!state) return kResultFalse;
    abmodulex::readState(state, box_);
    setParamNormalized(kParamTetrahedron, box_.normalized());
    return kResultOk;
}

tresult PLUGIN_API ABMODULEXProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    abmodulex::writeState(state, box_);
    return kResultOk;
}

tresult PLUGIN_API ABMODULEXProcessor::setBusArrangements(
    SpeakerArrangement* in, int32 numIn, SpeakerArrangement* out, int32 numOut) {
    if (numIn == 1 && numOut == 1 &&
        SpeakerArr::getChannelCount(in[0]) == 4 &&
        SpeakerArr::getChannelCount(out[0]) == 4)
        return SingleComponentEffect::setBusArrangements(in, numIn, out, numOut);
    return kResultFalse;
}

IPlugView* PLUGIN_API ABMODULEXProcessor::createView(FIDString name) {
    if (name && FIDStringsEqual(name, ViewType::kEditor))
        return new Seam::FixedEditor(this, "view", "abmodulex.uidesc");
    return nullptr;
}

} // namespace Seam

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)
    DEF_CLASS2(
        INLINE_UID_FROM_FUID(Seam::ABMODULEXProcessorUID),
        Steinberg::PClassInfo::kManyInstances,
        kVstAudioEffectClass,
        "SEAM ABMODULEX",
        0,
        "Fx|Tools",
        FULL_VERSION_STR,
        kVstVersionString,
        Seam::ABMODULEXProcessor::createInstance)
END_FACTORY
