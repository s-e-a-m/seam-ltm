//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — Implementation
//──────────────────────────────────────────────────────────────────────────
#include "bastone_processor.h"
#include "seam_editor.h"
#include "bastone_ids.h"
#include "bastone_views.h"
#include "bastone_proposals_view.h"
#include "seam_decoder_hub.h"
#include "seam_denormals.h"
#include "seam_hub_client.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioprocessoralgo.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <cstring>
#include <string>

namespace Seam {
using namespace Steinberg;
using namespace Steinberg::Vst;
using bastone::listFromNormalized;
using bastone::listToNormalized;

namespace {

// Equal travel, equal ratio: the cut, the sub, a section's frequency and Q.
class LogParameter : public RangeParameter {
public:
    LogParameter(const TChar* title, ParamID id, const TChar* units, double lo, double hi, double def,
                 int32 precision, int32 flags)
        : RangeParameter(title, id, units, lo, hi, def, 0, flags), lo_(lo), hi_(hi), def_(def) {
        setPrecision(precision);
        setNormalized(toNormalized(def));
        info.defaultNormalizedValue = getNormalized();
    }
    ParamValue toPlain(ParamValue n) const SMTG_OVERRIDE { return bastone::logFromNormalized(n, lo_, hi_, def_); }
    ParamValue toNormalized(ParamValue v) const SMTG_OVERRIDE { return bastone::logToNormalized(v, lo_, hi_, def_); }

private:
    double lo_, hi_, def_;
};

StringListParameter* list(const TChar* title, ParamID id, std::initializer_list<const TChar*> entries,
                          int32 flags) {
    auto* p = new StringListParameter(title, id, nullptr, flags | ParameterInfo::kIsList);
    for (auto* e : entries) p->appendString(e);
    return p;
}

// "P1 Hz" and its kin: section numbers from 1, as the window shows them.
void sectionTitle(TChar* out, int i, const char* field) {
    char s[32];
    std::snprintf(s, sizeof s, "P%d %s", i + 1, field);
    UString(out, 32).fromAscii(s);
}

constexpr int32 kAuto = ParameterInfo::kCanAutomate;

} // namespace

BASTONEProcessor::BASTONEProcessor() {}

tresult PLUGIN_API BASTONEProcessor::initialize(FUnknown* context) {
    tresult r = SingleComponentEffect::initialize(context);
    if (r != kResultOk) return r;

    // 4 in (AmbiX a0..a3) -> 4 out (LFU, RFD, RBU, LBD), as BASTOOGE.
    addAudioInput (STR16("AmbiX In"),  SpeakerArr::kAmbi1stOrderACN);
    addAudioOutput(STR16("STONE Out"), SpeakerArr::kAmbi1stOrderACN);

    parameters.addParameter(new LogParameter(STR16("Cut"), kCut, STR16("Hz"),
        bastone::kCutMin, bastone::kCutMax, bastone::kCutDefault, 0, kAuto));
    parameters.addParameter(list(STR16("Test"), kTest,
        {STR16("Normal"), STR16("W"), STR16("X"), STR16("Y"), STR16("Z")}, kAuto));
    // FLAT, flagged kIsBypass (#23). Without the flag the host bypasses by
    // itself and passes the input through: raw AmbiX W, Y, Z, X on the four
    // faces, unmatrixed, with the level of no calibration at all. With it,
    // the host hands its bypass button to this parameter, so the DAW's
    // bypass and the window's toggle do the same safe thing: the corrections
    // out at the same level, the matrix and the dipole high-pass kept
    // (seam_decoder.h). A deliberate departure from VST3's "a bypassed plugin
    // sounds like its input": for a decoder that input is not a usable sound.
    // The id, the state slot and the hub's field keep the name bypass.
    parameters.addParameter(STR16("Flat"), nullptr, 1, 0.0,
                            kAuto | Steinberg::Vst::ParameterInfo::kIsBypass, kBypass);
    // Body, STONE and the analyser tap describe the setup, not the sound of
    // a piece: not automatable.
    parameters.addParameter(list(STR16("Body"), kBody, {STR16("S.T.ONE"), STR16("S.T.OOGE mk2g")}, 0));
    parameters.addParameter(list(STR16("STONE"), kStone,
        {STR16("?"), STR16("1"), STR16("2"), STR16("3"), STR16("4"), STR16("5"), STR16("6"),
         STR16("7"), STR16("8")}, 0));
    parameters.addParameter(STR16("Sub HP"), nullptr, 1, 0.0, kAuto, kSubOn);
    parameters.addParameter(new LogParameter(STR16("Sub Hz"), kSubHz, STR16("Hz"),
        subhp::kHzMin, subhp::kHzMax, subhp::kHzDefault, 0, kAuto));
    parameters.addParameter(list(STR16("Analyser"), kTap, {STR16("Input"), STR16("Matrix")}, 0));
    // The fit's settings (plan 4): operator settings saved with the decoder,
    // never automated, since they are read only at the gesture of a fit.
    parameters.addParameter(new LogParameter(STR16("Fit Low"), kFitLo, STR16("Hz"),
        bastone::kFitLoMin, bastone::kFitLoMax, bastone::kFitLoDefault, 0, 0));
    parameters.addParameter(new LogParameter(STR16("Fit High"), kFitHi, STR16("Hz"),
        bastone::kFitHiMin, bastone::kFitHiMax, bastone::kFitHiDefault, 0, 0));
    parameters.addParameter(new RangeParameter(STR16("Room Limit"), kRoom, STR16("Hz"),
        bastone::kRoomMin, bastone::kRoomMax, bastone::kRoomDefault, 0, 0));

    for (int i = 0; i < piece::kSections; ++i) {
        TChar t[32];
        sectionTitle(t, i, "On");
        parameters.addParameter(t, nullptr, 1, 0.0, kAuto, pieceParam(i, kPieceOn));
        sectionTitle(t, i, "Type");
        parameters.addParameter(list(t, pieceParam(i, kPieceType),
            {STR16("Peak"), STR16("Low Shelf"), STR16("High Shelf")}, kAuto));
        sectionTitle(t, i, "Hz");
        parameters.addParameter(new LogParameter(t, pieceParam(i, kPieceHz), STR16("Hz"),
            piece::kHzMin, piece::kHzMax, piece::kDefaultHz[i], 0, kAuto));
        sectionTitle(t, i, "Q");
        parameters.addParameter(new LogParameter(t, pieceParam(i, kPieceQ), STR16(""),
            piece::kQMin, piece::kQMax, piece::kQDefault, 2, kAuto));
        sectionTitle(t, i, "Gain");
        auto* g = new RangeParameter(t, pieceParam(i, kPieceGain), STR16("dB"),
            piece::kGainMin, piece::kGainMax, 0.0, 0, kAuto);
        g->setPrecision(1);
        parameters.addParameter(g);
    }
    return kResultOk;
}

tresult PLUGIN_API BASTONEProcessor::terminate() {
    // A host may terminate without a final setActive(false): the member must
    // not outlive the instance (multipink_processor.cpp).
    HubClient::instance().unregisterMember(hubHandle_);
    hubHandle_ = SEAM_HUB_NO_HANDLE;
    return SingleComponentEffect::terminate();
}

void BASTONEProcessor::applyParams() {
    engine_.setBody(box_.body());
    engine_.setCut(box_.cut());
    engine_.setTest(box_.test());
    engine_.setBypass(box_.bypass());
    for (int i = 0; i < piece::kSections; ++i) engine_.setPiece(i, box_.piece(i));
    engine_.setSub(box_.subOn(), box_.subHz());
    engine_.setAnalyser(analyserWanted_.load(std::memory_order_relaxed), box_.tap());
}

void BASTONEProcessor::takeCalibration() {
    sections::Set cal[2];
    if (!mailbox_.take(cal)) return;
    engine_.setCalibration(decoder::Block::Difference, cal[bastone::kCalDifference]);
    engine_.setCalibration(decoder::Block::Common, cal[bastone::kCalCommon]);
}

// The cut published is the parameter's target, not the glide: the hub
// records a state only when it changes, and a 20 ms glide is not a change
// the sheet should read as dozens.
void BASTONEProcessor::publishHub() {
    readout_.stone.store((uint32_t)box_.stone(), std::memory_order_relaxed);
    if (hubHandle_ == SEAM_HUB_NO_HANDLE) return;
    HubClient::instance().publishState(hubHandle_, decoder::makeDecoderState(
        (uint32_t)box_.stone(), (int)box_.test(), box_.bypass(), box_.body(), box_.cut(),
        engine_.pieceOn(), box_.subOn(), box_.subHz(), processSetup.sampleRate,
        commonId_.load(std::memory_order_relaxed), differenceId_.load(std::memory_order_relaxed)));
}

// ── the exchange (plan 4) ───────────────────────────────────────────────────
bool BastoneHubPort::available() const {
    return HubClient::instance().available() && handle_ != SEAM_HUB_NO_HANDLE;
}
int32_t BastoneHubPort::proposals(uint64_t afterId, SeamHubProposal* out, int32_t max) {
    return HubClient::instance().proposals(afterId, out, max);
}
int32_t BastoneHubPort::lifecycle(uint64_t id) { return HubClient::instance().lifecycle(handle_, id); }
int32_t BastoneHubPort::transition(uint64_t id, int32_t to, bool byOperator, const char* detail) {
    return HubClient::instance().transition(handle_, id, to, byOperator, detail);
}
uint64_t BastoneHubPort::post(SeamHubProposal& p) { return HubClient::instance().post(handle_, p); }

bool BASTONEProcessor::hubAvailable() const { return hubPort_.available(); }

receiver::Context BASTONEProcessor::exchangeContext() const {
    receiver::Context c;
    c.stoneId = (uint32_t)box_.stone();
    c.body = (int)box_.body();
    c.cutHz = box_.cut();
    c.fs = processSetup.sampleRate > 0.0 ? processSetup.sampleRate : 48000.0;
    c.fitLo = box_.fitLo();
    c.fitHi = box_.fitHi();
    c.room = box_.room();
    mailbox_.last(c.inForce);
    c.commonId = commonId_.load(std::memory_order_relaxed);
    c.differenceId = differenceId_.load(std::memory_order_relaxed);
    return c;
}

void BASTONEProcessor::applyOutcome(const receiver::Outcome& o) {
    if (!o.changed) return;
    sections::Set cal[2];
    mailbox_.last(cal);
    const bool common = o.block == kSeamHubBlockCommon;
    cal[common ? bastone::kCalCommon : bastone::kCalDifference] = o.set;
    mailbox_.publish(cal);    // crossfaded in by the engine's CalBlock
    calIds_.applied(o.block, o.sectionsId);    // a local id when the hub did not record it
    commonId_.store(calIds_.common(), std::memory_order_relaxed);
    differenceId_.store(calIds_.difference(), std::memory_order_relaxed);
    if (o.hasDiff) { fitData_.diff = o.diff; fitData_.diffValid = true; }
}

std::string BASTONEProcessor::resetCalibration() {
    const receiver::Receiver::Cleared r = receiver_.clear(exchangeContext());
    const sections::Set empty[2];
    mailbox_.publish(empty);    // crossfaded out by the engine's CalBlock
    calIds_.applied(kSeamHubBlockDifference, r.differenceId);   // a local id when the hub did not record it
    calIds_.applied(kSeamHubBlockCommon, r.commonId);
    commonId_.store(calIds_.common(), std::memory_order_relaxed);
    differenceId_.store(calIds_.difference(), std::memory_order_relaxed);
    fitData_ = bastone::FitData{};
    // Piece/room: the box now, so the sound follows even before the host
    // answers, and the host through performEdit, so its project and the
    // window agree.
    for (int i = 0; i < piece::kSections; ++i) {
        box_.storePiece(i, piece::PieceSection{false, sections::Type::Peak, piece::kDefaultHz[i], piece::kQDefault, 0.0});
        for (int f = 0; f < kPieceFields; ++f) {
            const ParamID id = pieceParam(i, f);
            Parameter* p = parameters.getParameter(id);
            if (!p) continue;
            const ParamValue v = p->getInfo().defaultNormalizedValue;
            beginEdit(id);
            setParamNormalized(id, v);
            performEdit(id, v);
            endEdit(id);
        }
    }
    return r.message;
}

tresult PLUGIN_API BASTONEProcessor::setActive(TBool state) {
    if (state) {
        applyParams();                          // the recalled values become the targets...
        takeCalibration();
        engine_.prepare(processSetup.sampleRate);   // ...and prepare snaps to them, no glide
        sinceLevels_ = 0;
        // A second setActive(true) without a setActive(false) between them
        // must not register again (multipink_processor.cpp).
        if (hubHandle_ == SEAM_HUB_NO_HANDLE)
            hubHandle_ = HubClient::instance().registerMember(
                "bastone", SEAM_HUB_BIT(kSeamHubDecoder) | SEAM_HUB_BIT(kSeamHubSections),
                SEAM_HUB_BIT(kSeamHubBandTable), hubInstance_);
        readout_.hub.store(hubHandle_ != SEAM_HUB_NO_HANDLE ? 1 : 0, std::memory_order_relaxed);
        readout_.instance.store(hubInstance_, std::memory_order_relaxed);
        readout_.publish(engine_);
        publishHub();
    } else {
        HubClient::instance().unregisterMember(hubHandle_);
        hubHandle_ = SEAM_HUB_NO_HANDLE;
        readout_.hub.store(0, std::memory_order_relaxed);
    }
    return SingleComponentEffect::setActive(state);
}

void BASTONEProcessor::readParameterChanges(ProcessData& data) {
    auto* changes = data.inputParameterChanges;
    if (!changes) return;
    for (int32 i = 0; i < changes->getParameterCount(); ++i) {
        IParamValueQueue* q = changes->getParameterData(i);
        if (!q) continue;
        // The last point of the block, applied at its start (suite convention).
        int32 off; ParamValue v;
        const int32 np = q->getPointCount();
        if (np <= 0 || q->getPoint(np - 1, off, v) != kResultOk) continue;
        const ParamID id = q->getParameterId();
        switch (id) {
            case kCut:    box_.storeCut(bastone::logFromNormalized(v, bastone::kCutMin, bastone::kCutMax, bastone::kCutDefault)); break;
            case kTest:   box_.storeTest((decoder::Test)listFromNormalized(v, bastone::kTestSteps)); break;
            case kBypass: box_.storeBypass(v >= 0.5); break;
            case kBody:   box_.storeBody(bastone::bodyFromIndex(listFromNormalized(v, bastone::kBodySteps))); break;
            case kStone:  box_.storeStone(listFromNormalized(v, bastone::kStoneSteps)); break;
            case kSubOn:  box_.storeSubOn(v >= 0.5); break;
            case kSubHz:  box_.storeSubHz(bastone::logFromNormalized(v, subhp::kHzMin, subhp::kHzMax, subhp::kHzDefault)); break;
            case kTap:    box_.storeTap(listFromNormalized(v, bastone::kTapSteps) == 1 ? decoder::Tap::Matrix : decoder::Tap::Input); break;
            case kFitLo:  box_.storeFitLo(bastone::logFromNormalized(v, bastone::kFitLoMin, bastone::kFitLoMax, bastone::kFitLoDefault)); break;
            case kFitHi:  box_.storeFitHi(bastone::logFromNormalized(v, bastone::kFitHiMin, bastone::kFitHiMax, bastone::kFitHiDefault)); break;
            case kRoom:   box_.storeRoom(bastone::linFromNormalized(v, bastone::kRoomMin, bastone::kRoomMax, bastone::kRoomDefault)); break;
            default:
                if (id >= kPieceBase && id < kPieceBase + kPieceFields * piece::kSections) {
                    const int s = (int)(id - kPieceBase) / kPieceFields, f = (int)(id - kPieceBase) % kPieceFields;
                    switch (f) {
                        case kPieceOn:   box_.storePieceOn(s, v >= 0.5); break;
                        case kPieceType: box_.storePieceType(s, 1 + listFromNormalized(v, bastone::kTypeSteps)); break;
                        case kPieceHz:   box_.storePieceHz(s, bastone::logFromNormalized(v, piece::kHzMin, piece::kHzMax, piece::kDefaultHz[s])); break;
                        case kPieceQ:    box_.storePieceQ(s, bastone::logFromNormalized(v, piece::kQMin, piece::kQMax, piece::kQDefault)); break;
                        case kPieceGain: box_.storePieceGain(s, bastone::linFromNormalized(v, piece::kGainMin, piece::kGainMax, 0.0)); break;
                        default: break;
                    }
                }
                break;
        }
    }
}

tresult PLUGIN_API BASTONEProcessor::process(ProcessData& data) {
    readParameterChanges(data);
    applyParams();
    takeCalibration();
    publishHub();     // RT-safe; the hub records only changes

    if (data.numInputs == 0 || data.numOutputs == 0) return kResultOk;

    const int32 inCh  = data.inputs[0].numChannels;
    const int32 outCh = data.outputs[0].numChannels;
    const uint32 bytes = getSampleFramesSizeInBytes(processSetup, data.numSamples);
    void** in  = getChannelBuffersPointer(processSetup, data.inputs[0]);
    void** out = getChannelBuffersPointer(processSetup, data.outputs[0]);

    // No silent-input shortcut: every filter rings on after the input stops
    // (bastooge_processor.cpp), so the outputs are never flagged silent.
    data.outputs[0].silenceFlags = 0;

    if (inCh < 4 || outCh < 4) {
        for (int32 c = 0; c < outCh; ++c) memset(out[c], 0, bytes);
        readout_.publish(engine_);
        return kResultOk;
    }

    {
        ScopedNoDenormals noDenormals;
        if (data.symbolicSampleSize == kSample32)
            engine_.process<Sample32>(reinterpret_cast<const Sample32* const*>(in),
                                      reinterpret_cast<Sample32* const*>(out), data.numSamples);
        else
            engine_.process<Sample64>(reinterpret_cast<const Sample64* const*>(in),
                                      reinterpret_cast<Sample64* const*>(out), data.numSamples);
    }
    readout_.publish(engine_);

    // The analyser's picture, 30 times a second while the window is open.
    if (engine_.analyserOn()) {
        sinceLevels_ += data.numSamples;
        if (sinceLevels_ * 30 >= (int64_t)processSetup.sampleRate) {
            engine_.publishLevels(levels_);
            sinceLevels_ = 0;
        }
    }
    return kResultOk;
}

tresult PLUGIN_API BASTONEProcessor::canProcessSampleSize(int32 s) {
    return (s == kSample32 || s == kSample64) ? kResultTrue : kResultFalse;
}

void BASTONEProcessor::syncParamsFromBox() {
    setParamNormalized(kCut, bastone::logToNormalized(box_.cut(), bastone::kCutMin, bastone::kCutMax, bastone::kCutDefault));
    setParamNormalized(kTest, listToNormalized((int)box_.test(), bastone::kTestSteps));
    setParamNormalized(kBypass, box_.bypass() ? 1.0 : 0.0);
    setParamNormalized(kBody, listToNormalized(bastone::bodyToIndex(box_.body()), bastone::kBodySteps));
    setParamNormalized(kStone, listToNormalized(box_.stone(), bastone::kStoneSteps));
    setParamNormalized(kSubOn, box_.subOn() ? 1.0 : 0.0);
    setParamNormalized(kSubHz, bastone::logToNormalized(box_.subHz(), subhp::kHzMin, subhp::kHzMax, subhp::kHzDefault));
    setParamNormalized(kTap, box_.tap() == decoder::Tap::Matrix ? 1.0 : 0.0);
    setParamNormalized(kFitLo, bastone::logToNormalized(box_.fitLo(), bastone::kFitLoMin, bastone::kFitLoMax, bastone::kFitLoDefault));
    setParamNormalized(kFitHi, bastone::logToNormalized(box_.fitHi(), bastone::kFitHiMin, bastone::kFitHiMax, bastone::kFitHiDefault));
    setParamNormalized(kRoom, bastone::linToNormalized(box_.room(), bastone::kRoomMin, bastone::kRoomMax, bastone::kRoomDefault));
    for (int i = 0; i < piece::kSections; ++i) {
        const piece::PieceSection p = box_.piece(i);
        setParamNormalized(pieceParam(i, kPieceOn), p.on ? 1.0 : 0.0);
        setParamNormalized(pieceParam(i, kPieceType), listToNormalized((int)(uint32_t)p.type - 1, bastone::kTypeSteps));
        setParamNormalized(pieceParam(i, kPieceHz), bastone::logToNormalized(p.hz, piece::kHzMin, piece::kHzMax, piece::kDefaultHz[i]));
        setParamNormalized(pieceParam(i, kPieceQ), bastone::logToNormalized(p.q, piece::kQMin, piece::kQMax, piece::kQDefault));
        setParamNormalized(pieceParam(i, kPieceGain), bastone::linToNormalized(p.gainDb, piece::kGainMin, piece::kGainMax, 0.0));
    }
}

tresult PLUGIN_API BASTONEProcessor::setState(IBStream* state) {
    if (!state) return kResultFalse;
    sections::Set cal[2];
    bastone::readState(state, box_, cal, &fitData_);
    mailbox_.publish(cal);    // reaches the audio thread whole, at its next block
    // Hub ids are session-scoped and not stored: a recalled calibration gets
    // a local id (receiver::CalIds), so only tables measured since the
    // recall match it, never one measured under an earlier block.
    calIds_.recalled();
    commonId_.store(calIds_.common(), std::memory_order_relaxed);
    differenceId_.store(calIds_.difference(), std::memory_order_relaxed);
    syncParamsFromBox();
    return kResultOk;
}

tresult PLUGIN_API BASTONEProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    sections::Set cal[2];
    mailbox_.last(cal);
    bastone::writeState(state, box_, cal, fitData_);
    return kResultOk;
}

// 4 in, 4 out, nothing else (as bamodulex and BASTOOGE).
tresult PLUGIN_API BASTONEProcessor::setBusArrangements(
    SpeakerArrangement* in, int32 numIn, SpeakerArrangement* out, int32 numOut) {
    if (numIn == 1 && numOut == 1 &&
        SpeakerArr::getChannelCount(in[0]) == 4 &&
        SpeakerArr::getChannelCount(out[0]) == 4)
        return SingleComponentEffect::setBusArrangements(in, numIn, out, numOut);
    return kResultFalse;
}

IPlugView* PLUGIN_API BASTONEProcessor::createView(FIDString name) {
    if (name && FIDStringsEqual(name, ViewType::kEditor))
        return new Seam::FixedEditor(this, "view", "bastone.uidesc");
    return nullptr;
}

VSTGUI::CView* PLUGIN_API BASTONEProcessor::createCustomView(
    VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes&,
    const VSTGUI::IUIDescription* description, VSTGUI::VST3Editor*) {
    if (!name) return nullptr;
    const std::string n(name);
    VSTGUI::CFontRef font = description ? description->getFont("InfoFont") : nullptr;
    if (!font) font = VSTGUI::kNormalFontSmall;
    VSTGUI::CColor text = VSTGUI::kWhiteCColor, structure(0x88, 0x88, 0x88, 0xff);
    VSTGUI::CColor azure(0x4a, 0x9e, 0xc8, 0xff), gold(0xc8, 0xa2, 0x4a, 0xff), red(0xc0, 0x40, 0x40, 0xff);
    if (description) {
        description->getColor("TextLight", text);
        description->getColor("Structure", structure);
        description->getColor("SliderActive", azure);
        description->getColor("MeterFill", gold);
        description->getColor("MeterInv", red);
    }
    // The uidesc's origin and size are applied to each view after creation.
    if (n == "BastoneReadout")
        return new bastone::ReadoutView(VSTGUI::CRect(0, 0, 560, 32), &readout_, font, text);
    if (n == "BastoneCalibration")
        return new bastone::CalibrationView(VSTGUI::CRect(0, 0, 270, 192), &mailbox_,
                                            [this] { return differenceStale(); }, font, text);
    if (n == "BastoneProposals")
        return new bastone::ProposalsView(VSTGUI::CRect(0, 0, 560, 96), this, font, text, structure, azure);
    if (n == "BastoneAnalyser")
        return new bastone::AnalyserView(VSTGUI::CRect(0, 0, 560, 150), &levels_, &analyserWanted_,
                                         font, structure, text, {{text, azure, gold, red}});
    return nullptr;
}

} // namespace Seam

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)
    DEF_CLASS2(
        INLINE_UID_FROM_FUID(Seam::BASTONEProcessorUID),
        Steinberg::PClassInfo::kManyInstances,
        kVstAudioEffectClass,
        "SEAM BASTONE",
        0,
        "Fx|Spatial",
        FULL_VERSION_STR,
        kVstVersionString,
        Seam::BASTONEProcessor::createInstance)
END_FACTORY
