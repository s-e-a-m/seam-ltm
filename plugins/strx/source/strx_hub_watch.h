//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · strx — the GUI thread's cached view of the hub.
//
// GUI THREAD ONLY. strx's audio thread must never touch the bus (hub
// contract); what the DSP needs reaches it through the processor's
// atomics, which this watch writes.
//
// Two views want the bus now: the status line at ~10 Hz and the spectrum at
// ~30 Hz. Two independent snapshots would show different instants and could
// disagree about which emitter is "the" emitter. This watch snapshots at most
// once per kMinIntervalMs and hands both views the SAME digest — the same
// lesson reference_lockfree_spsc_triplebuffer records for the analysis frame,
// applied to the bus.
//──────────────────────────────────────────────────────────────────────────
#pragma once

#include "seam_hub_client.h"
#include "strx_hub_digest.h"

#include <atomic>
#include <chrono>

namespace Seam { namespace strx {

class HubWatch {
public:
    static constexpr int kMinIntervalMs = 80;   // finer than the 10 Hz status line

    // `glideOut`, `holdEpochOut` and `sessionEpochOut` are the processor's
    // atomics, read by the audio thread once per process() block.
    // `bandEpochOut` moves when the decoder strx would attach to a table
    // changes state, so the processor restarts the band averages (plan 4).
    HubWatch(std::atomic<bool>& glideOut, std::atomic<uint32_t>& holdEpochOut,
                std::atomic<uint32_t>& sessionEpochOut, std::atomic<uint32_t>& bandEpochOut)
        : glide_(glideOut), holdEpoch_(holdEpochOut), sessionEpoch_(sessionEpochOut),
          bandEpoch_(bandEpochOut) {}

    // GUI thread. Re-snapshots at most every kMinIntervalMs; otherwise returns
    // the cached digest, so two views polling at different rates see one state.
    const HubDigest& poll() {
        const auto now = std::chrono::steady_clock::now();
        const auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_).count();
        if (primed_ && ms < kMinIntervalMs) return digest_;
        last_   = now;
        primed_ = true;

        auto& client = HubClient::instance();
        const bool avail = client.available();
        const int32_t n = avail ? client.members(recs_, SEAM_HUB_MAX_MEMBERS) : 0;
        digest_ = digest(recs_, n, avail);

        // Drive the DSP. setGlideMode is idempotent, so publishing every poll
        // costs nothing; the hold epoch only moves when a new pass starts.
        // The actual decision — session start vs pass boundary, with the
        // per-emitter sentinel — is holdAction(), next to digest(), pure and
        // unit-tested, so this watch keeps only the snapshot + rate-limit +
        // atomic-store duties.
        glide_.store(digest_.glide, std::memory_order_relaxed);
        // lastParams_ is the third sentinel: a generation-parameter change
        // (e.g. Level during LOOP) also forces SessionStart, see holdAction().
        switch (holdAction(digest_, lastPass_, lastParams_)) {
        case HoldAction::SessionStart:
            // The processor's session branch clears BOTH accumulation and
            // hold, so a session start bumps only this epoch: bumping
            // holdEpoch too would race a fold against the just-cleared hold.
            sessionEpoch_.fetch_add(1, std::memory_order_relaxed);
            break;
        case HoldAction::PassBoundary:
            holdEpoch_.fetch_add(1, std::memory_order_relaxed);
            break;
        case HoldAction::None:
            break;
        }
        // A non-glide (pink) emitter taking over the bus permanently ends the
        // measurement session it interrupts — GS's "last measure wins" rule
        // (2026-07-21). The processor's session branch already clears both
        // accumulation and hold on any sessionEpoch bump, so an empty acc is
        // harmless here; this just makes sure the NEXT glide session (whether
        // it's the same emitter resuming or a different one) starts clean
        // rather than folding into whatever the interrupted session left
        // behind.
        if (pinkTakeover(digest_, lastNonGlideActive_))
            sessionEpoch_.fetch_add(1, std::memory_order_relaxed);
        // The decoder a table would carry: the one for the sounding emitter's
        // STONE (decoderFor). A change of its state restarts the bands, the
        // first sighting does not (nothing was averaged under another mode).
        const uint32_t stone = digest_.firstActive >= 0 ? recs_[digest_.firstActive].state.stoneId : 0u;
        decoder_ = decoderFor(recs_, n, stone);
        const uint64_t key = decoderKey(decoder_);
        if (keyPrimed_ && key != lastDecoderKey_) bandEpoch_.fetch_add(1, std::memory_order_relaxed);
        lastDecoderKey_ = key;
        keyPrimed_ = true;
        return digest_;
    }

    const SeamHubMember* records() const { return recs_; }
    // The decoder found by the last poll, or null; points into records().
    const SeamHubMember* decoder() const { return decoder_; }

private:
    std::atomic<bool>&     glide_;
    std::atomic<uint32_t>& holdEpoch_;
    std::atomic<uint32_t>& sessionEpoch_;
    std::atomic<uint32_t>& bandEpoch_;
    const SeamHubMember*   decoder_ = nullptr;
    uint64_t               lastDecoderKey_ = 0;
    bool                   keyPrimed_ = false;
    SeamHubMember          recs_[SEAM_HUB_MAX_MEMBERS] = {};
    HubDigest           digest_;
    uint64_t               lastPass_ = 0;
    GlideParams            lastParams_;
    bool                   lastNonGlideActive_ = false;
    bool                   primed_   = false;
    std::chrono::steady_clock::time_point last_{};
};

}} // namespace Seam::strx
