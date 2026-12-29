#include "grappolo_processor.h"
#include "grappolo_ids.h"
#include "grappolo_board.h"
#include "grappolo_view.h"
#include "grappolo_buttons.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioprocessoralgo.h"
#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "seam_denormals.h"
#include "seam_editor.h"
#include "seam_state.h"

#include <algorithm>
#include <cstring>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Seam {

namespace {

constexpr double kManualMin = -60.0, kManualMax = 0.0, kMeterMax = 130.0;

// dB(C) beside the cluster; 0 is "not given" and shows as a dash.
struct MeterParameter : RangeParameter {
    MeterParameter() : RangeParameter(STR16("Sound level"), kGrappoloMeter, STR16("dB(C)"),
                                      0.0, kMeterMax, 0.0, 0, 0) { setPrecision(1); }
    void toString(ParamValue n, String128 text) const SMTG_OVERRIDE {
        if (toPlain(n) <= 0.0) UString(text, 128).fromAscii("-");
        else RangeParameter::toString(n, text);
    }
};

double fieldFromNormalized(ParamID id, double n) {
    switch (id) {
        case kGrappoloMics:   return n >= 0.5 ? 8.0 : 4.0;
        case kGrappoloTarget: return n >= 0.5 ? 0.0 : 1.0;   // hub first, manual second
        case kGrappoloManual: return kManualMin + n * (kManualMax - kManualMin);
        default:              return n * kMeterMax;
    }
}
double fieldToNormalized(ParamID id, double v) {
    switch (id) {
        case kGrappoloMics:   return v == 8.0 ? 1.0 : 0.0;
        case kGrappoloTarget: return v == 0.0 ? 1.0 : 0.0;
        case kGrappoloManual: return (v - kManualMin) / (kManualMax - kManualMin);
        default:              return v / kMeterMax;
    }
}

} // namespace

tresult PLUGIN_API GrappoloProcessor::initialize(FUnknown* context) {
    tresult r = SingleComponentEffect::initialize(context);
    if (r != kResultOk) return r;

    // Four by default; setBusArrangements takes any equal width.
    addAudioInput (STR16("Microphones"), SpeakerArr::kAmbi1stOrderACN);
    addAudioOutput(STR16("Output"),      SpeakerArr::kAmbi1stOrderACN);

    auto* mics = new StringListParameter(STR16("Microphones"), kGrappoloMics, nullptr,
                                         ParameterInfo::kIsList);
    mics->appendString(STR16("4"));
    mics->appendString(STR16("8"));
    parameters.addParameter(mics);

    auto* target = new StringListParameter(STR16("Target"), kGrappoloTarget, nullptr,
                                           ParameterInfo::kIsList);
    target->appendString(STR16("hub"));
    target->appendString(STR16("manual"));
    parameters.addParameter(target);

    auto* manual = new RangeParameter(STR16("Manual target"), kGrappoloManual, STR16("dBFS"),
                                      kManualMin, kManualMax, -23.0, 0, 0);
    manual->setPrecision(1);
    parameters.addParameter(manual);
    parameters.addParameter(new MeterParameter);
    return kResultOk;
}

void GrappoloProcessor::store(ParamID id, double normalized) {
    if (id < kGrappoloMics || id > kGrappoloMeter) return;
    const double n = std::min(1.0, std::max(0.0, normalized));
    fields_[id - kGrappoloMics].store(fieldFromNormalized(id, n), std::memory_order_relaxed);
}

grappolo::Snapshot GrappoloProcessor::latest() {
    const auto now = std::chrono::steady_clock::now();
    if (matcher_.tryRead(latest_)) heardAt_ = now;
    const double age = std::chrono::duration<double>(now - heardAt_).count();
    // Whatever the averages hold is from before the stop, and the knobs may
    // have been turned since: when the audio comes back, start again.
    if (age > grappolo::kStaleSec) matcher_.requestReset();
    return grappolo::whileHeard(latest_, age);
}

grappolo::State GrappoloProcessor::settings() const {
    double v[grappolo::kStateFields];
    for (int i = 0; i < grappolo::kStateFields; ++i) v[i] = fields_[i].load(std::memory_order_relaxed);
    return grappolo::fromFields(v);
}

tresult PLUGIN_API GrappoloProcessor::setParamNormalized(ParamID id, ParamValue v) {
    const tresult r = SingleComponentEffect::setParamNormalized(id, v);
    if (r == kResultTrue) store(id, v);
    return r;
}

tresult PLUGIN_API GrappoloProcessor::setActive(TBool state) {
    if (state) matcher_.prepare(processSetup.sampleRate);
    return SingleComponentEffect::setActive(state);
}

tresult PLUGIN_API GrappoloProcessor::process(ProcessData& data) {
    if (auto* changes = data.inputParameterChanges) {
        for (int32 i = 0; i < changes->getParameterCount(); ++i) {
            IParamValueQueue* q = changes->getParameterData(i);
            int32 off; ParamValue v;
            if (q && q->getPointCount() > 0 &&
                q->getPoint(q->getPointCount() - 1, off, v) == kResultOk)
                store(q->getParameterId(), v);
        }
    }
    if (data.numInputs == 0 || data.numOutputs == 0 || data.numSamples <= 0) return kResultOk;

    AudioBusBuffers& in  = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    const int32 channels = std::min(in.numChannels, out.numChannels);
    void** pin  = getChannelBuffersPointer(processSetup, in);
    void** pout = getChannelBuffersPointer(processSetup, out);
    if (!pin || !pout) return kResultOk;

    auto run = [&](auto* const* from, auto* const* to) {
        {
            ScopedNoDenormals noDenormals;   // the filters decay when the noise stops
            matcher_.process(from, channels, data.numSamples);
        }
        grappolo::passThrough(from, to, channels, data.numSamples);
    };
    if (data.symbolicSampleSize == kSample32)
        run((const Sample32* const*)pin, (Sample32* const*)pout);
    else
        run((const Sample64* const*)pin, (Sample64* const*)pout);

    out.silenceFlags = in.silenceFlags;
    return kResultOk;
}

tresult PLUGIN_API GrappoloProcessor::canProcessSampleSize(int32 s) {
    return (s == kSample32 || s == kSample64) ? kResultTrue : kResultFalse;
}

// One input and one output of the same width, 1 to 64 channels. The first
// eight are measured, and how many microphones there are is said in the
// window, never guessed from the width.
tresult PLUGIN_API GrappoloProcessor::setBusArrangements(
    SpeakerArrangement* ins, int32 numIns, SpeakerArrangement* outs, int32 numOuts) {
    if (numIns != 1 || numOuts != 1 || !ins || !outs) return kResultFalse;
    const int32 n = SpeakerArr::getChannelCount(ins[0]);
    if (n < 1 || n != SpeakerArr::getChannelCount(outs[0])) return kResultFalse;
    return SingleComponentEffect::setBusArrangements(ins, numIns, outs, numOuts);
}

tresult PLUGIN_API GrappoloProcessor::setState(IBStream* state) {
    if (!state) return kResultFalse;
    double v[grappolo::kStateFields];
    grappolo::toFields(grappolo::State{}, v);
    readStateDoubles(state, v, grappolo::kStateFields);
    grappolo::State s = grappolo::fromFields(v);
    grappolo::sanitize(s);
    grappolo::toFields(s, v);
    for (int i = 0; i < grappolo::kStateFields; ++i)
        setParamNormalized(kGrappoloMics + i, fieldToNormalized(kGrappoloMics + i, v[i]));
    return kResultOk;
}

tresult PLUGIN_API GrappoloProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    double v[grappolo::kStateFields];
    grappolo::toFields(settings(), v);
    IBStreamer s(state, kLittleEndian);
    for (double x : v)
        if (!s.writeDouble(x)) return kResultFalse;
    return kResultOk;
}

IPlugView* PLUGIN_API GrappoloProcessor::createView(FIDString name) {
    if (name && FIDStringsEqual(name, ViewType::kEditor))
        return new Seam::FixedEditor(this, "editor", "grappolo.uidesc");
    return nullptr;
}

VSTGUI::CView* PLUGIN_API GrappoloProcessor::createCustomView(
    VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes&,
    const VSTGUI::IUIDescription* description, VSTGUI::VST3Editor*) {
    if (!name || !description) return nullptr;
    const std::string view(name);
    // Sizes come from the uidesc after creation.
    if (view == kViewGrappoloBoard)
        return new GrappoloBoard(VSTGUI::CRect(0, 0, 560, 140), this, description);
    if (view == kViewGrappoloButtons)
        return new GrappoloButtons(VSTGUI::CRect(0, 0, 560, 46), this, description,
                                   "/Volumes/Aleph/grappolo");
    return nullptr;
}

} // namespace Seam

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)
    DEF_CLASS2(INLINE_UID_FROM_FUID(Seam::GrappoloProcessorUID),
               PClassInfo::kManyInstances, kVstAudioEffectClass,
               "SEAM GRAPPOLO", Vst::kDistributable,
               "Fx|Analyzer", FULL_VERSION_STR, kVstVersionString,
               Seam::GrappoloProcessor::createInstance)
END_FACTORY
