//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — the generic decoder of the STONE family
//
// FAUST REFERENCE (seam.st.lib):
//   stt.bastone(body, fc, test, flat, gw, gf, dg, diff, cg, common, piece, subon, subhz)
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
//     calibration, state only, fitted from strx's band tables and applied by
//     the operator's gesture (plan 4 of the hub, seam_decoder_receiver.h);
//   - the piece/room parametric: eight sections by hand, automatable;
//   - the sub high-pass: LR4, 40-200 Hz, off by default;
//   - the analyser of W, X, Y, Z on strx's bands, at the input or where the
//     matrix receives them, running only while the window is open.
//
// The hub: BASTONE registers as `bastone`, says `decoder` and `sections`,
// hears `band-table`. A table it hears waits in the window until the operator
// applies or ignores it; nothing it hears changes its sound by itself. Without
// the dylib it decodes the same and says HUB UNAVAILABLE.
//
// State: 248 little-endian doubles, append-only (bastone_state.h).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "pluginterfaces/vst/ivstplugview.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "bastone_state.h"
#include "seam_decoder.h"
#include "seam_decoder_readout.h"
#include "seam_decoder_receiver.h"

#include <atomic>
#include <cstdint>
#include <string>

namespace Seam {

// The receiver's way to the hub (seam_decoder_receiver.h), through the
// module's HubClient and this instance's registration. GUI thread.
struct BastoneHubPort : receiver::HubPort {
    explicit BastoneHubPort(const int32_t& handle) : handle_(handle) {}
    bool available() const override;
    int32_t proposals(uint64_t afterId, SeamHubProposal* out, int32_t max) override;
    int32_t lifecycle(uint64_t id) override;
    int32_t transition(uint64_t id, int32_t to, bool byOperator, const char* detail) override;
    uint64_t post(SeamHubProposal& p) override;
private:
    const int32_t& handle_;
};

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

    // ── the exchange, for the window (GUI thread) ──────────────────────────
    receiver::Receiver& exchange() { return receiver_; }
    // What a gesture is made against: the settings, the sets in force, the ids.
    receiver::Context exchangeContext() const;
    // Install a fit: the new set to the audio thread through the mailbox, its
    // sections id into the decoder state, the difference data into the state.
    void applyOutcome(const receiver::Outcome& o);
    bool differenceDataValid() const { return fitData_.diffValid; }
    const exchange::DiffData& differenceData() const { return fitData_.diff; }
    bool differenceStale() const {
        return receiver::differenceStale(fitData_.diffValid, fitData_.diff, (int)box_.body(), box_.cut());
    }
    bool hubAvailable() const;
    // RESET (2026-12-04): as if the plugin were thrown away and opened again,
    // keeping what the operator declared once. Both calibration blocks and
    // their gain emptied, the difference data forgotten, the eight piece/room
    // sections back to their defaults (through the host, so it records
    // them). SETUP (STONE, body, analyser, fit range, room) and DECODER
    // (cut, test, sub, FLAT) stay. Returns the status line.
    std::string resetCalibration();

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
    // The sections proposals applied, said in the decoder state; written by
    // the GUI thread at a gesture or a recall, read by publishHub().
    std::atomic<uint64_t> commonId_{0}, differenceId_{0};
    receiver::CalIds      calIds_;            // GUI thread: what the atomics say
    BastoneHubPort      hubPort_{hubHandle_};
    receiver::Receiver  receiver_{hubPort_};
};

} // namespace Seam
