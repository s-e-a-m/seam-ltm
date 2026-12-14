//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder.h — the decoder engine of the STONE family
//
// FAUST REFERENCE (seam.st.lib):
//   stt.bastone(body, fc, test, flat, gw, gf, dg, diff, cg, common, piece, subon, subhz)
//     = selector(test)
//       : W  -> bell(body_bell(body, fc)) -> ap(fc) -> sections(diff)  [flat: *(gw)]
//         XYZ -> hp(fc) -> hp(fc)
//       : sam.bamodulex
//       : per face sections(common) : sections(piece)               [flat: *(gf)]
//       : sub_hp(subon, subhz)
//
//   AmbiX ─┬─ W ─────── bell(fc) → all-pass(fc) → [difference block] ─┐
//          └─ X, Y, Z ─ high-pass LR4(fc) ─────────────────────────────┴─ matrix ─ [common block] ─ [piece/room] ─ [sub high-pass] ─ 4 faces
//
// One engine for BASTONE and, in its second edition, BASTOOGE (spec, Design
// 6). The front of it is BASTOOGE's (bastooge_dsp.h), kept operation for
// operation, so that with the mk2g body, the blocks empty and the sub off
// the output equals BASTOOGE's sample for sample: an empty calibration block
// and an all-off piece/room block return x exactly, and a settled-off sub
// high-pass returns x exactly. seam_decoder_test checks it.
//
// Input: AmbiX ACN a0..a3 = W, Y, Z, X. Output: LFU, RFD, RBU, LBD.
// FLAT (#23; the parameter and these calls keep the name bypass, which the
// state and the hub carry) takes out the corrections of the place: the
// difference block, the common block with its broadband gain, the piece/room
// sections. It keeps the body bell (the instrument, not the room), the dipole
// high-passes and with them the W all-pass (the pair keeps W in phase with
// the dipoles), the matrix and the sub high-pass (the system). Each removed
// path becomes a flat gain, its power on pink noise as it reaches the block
// (seam_decoder_flat.h), so FLAT compares colour, not loudness: the LEAP
// preset is -15 dB in the middle, and a plain bypass jumped by that much.
// Both paths run all the time; the switch is a linear crossfade of 50 ms
// before the sub high-pass (correlated signals, as CalBlock), and the gains
// glide by the cut's one-pole when a target moves. Unlike BASTOOGE's bypass,
// FLAT is no longer the Faust select2 around the whole front.
//
// What moves, and how (choices, not in the Faust, which is static):
//   - the cut: BASTOOGE's one-pole of 20 ms, stepped every 16 samples;
//   - the body: a weight from the old body's bell to the new one's, by the
//     same one-pole, f0 in log and Q and gain linearly; settled, the bell is
//     bodyBell(body, cut) itself, so the mk2g path stays bit-equal to
//     BASTOOGE through cut automation;
//   - calibration: CalBlock's 50 ms crossfade (seam_sections.h);
//   - piece/room: gliding sections (seam_piece.h);
//   - sub high-pass: a 20 ms crossfade on/off (seam_subhp.h);
//   - FLAT: a 50 ms linear crossfade; its gains glide as the cut does.
//
// The analyser (seam_decoder_analyser.h) is fed only while on: what the
// decoder decodes (after the test selector) or what the matrix receives
// (after the pre-matrix filters and the bypass choice), reordered from ACN
// to W, X, Y, Z. It never touches the output.
//
// Everything here runs on the audio thread; nothing locks or allocates. The
// set* calls are audio-thread calls too: the processor hands values over
// through its atomics and mailbox (bastone_state.h).
// Written 2026-11-28 (plan 3 of the hub).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "bamodulex_dsp.h"
#include "seam_decoder_analyser.h"
#include "seam_decoder_flat.h"
#include "seam_piece.h"
#include "seam_sections.h"
#include "seam_st.h"
#include "seam_subhp.h"
#include "seam_svf.h"

#include <algorithm>
#include <cmath>

namespace Seam::decoder {

enum class Test : int { Normal = 0, W = 1, X = 2, Y = 3, Z = 4 };
enum class Block : int { Common = 1, Difference = 2 };   // SeamHubBlock

class Engine {
public:
    void prepare(double fs) {
        fs_ = fs;
        cutSmooth_ = cutTarget_;
        alpha_ = 1.0 - std::exp(-(double)kBlock / (kTauSeconds * fs_));
        oldBody_ = body_;
        beta_ = 1.0;
        design();
        computeGains();
        gw_ = gwT_;
        gf_ = gfT_;
        mix_ = bypass_ ? 1.0 : 0.0;
        mixStep_ = 1.0 / (kFlatFadeSeconds * fs_);
        reset();
        diff_.prepare(fs_);
        for (int f = 0; f < 4; ++f) {
            common_[f].prepare(fs_);
            piece_[f].prepare(fs_);
            sub_[f].prepare(fs_);
        }
        analyser_.prepare(fs_);
        chunkFill_ = 0;
    }

    void reset() {
        wBell_.reset();
        wAp_.reset();
        for (auto& d : dip_) for (auto& s : d) s.reset();
        diff_.reset();
        for (int f = 0; f < 4; ++f) { common_[f].reset(); piece_[f].reset(); sub_[f].reset(); }
        analyser_.reset();
    }

    void setBody(st::Body b) {
        if (b != st::Body::Stone) b = st::Body::Mk2g;
        if (b == body_) return;
        // A change during a glide restarts from the body last asked for: the
        // two tables differ by tenths of a dB, so the step is below hearing.
        oldBody_ = body_;
        body_ = b;
        beta_ = 0.0;
        gainsDirty_ = true;
    }
    void setCut(double fcHz) {
        const double t = std::max(st::kMk2gCutMin, std::min(st::kMk2gCutMax, fcHz));
        if (t != cutTarget_) gainsDirty_ = true;
        cutTarget_ = t;
    }
    void setBypass(bool on) { bypass_ = on; }
    void setTest(Test t) {
        const int v = (int)t;
        test_ = (v >= 0 && v <= 4) ? t : Test::Normal;
    }
    void setCalibration(Block b, const sections::Set& s) {
        if (b == Block::Difference) { diff_.setTarget(s); diffT_ = sections::sanitize(s); }
        else { for (auto& c : common_) c.setTarget(s); commonT_ = sections::sanitize(s); }
        gainsDirty_ = true;
    }
    // The processor re-sends all eight sections on every block: the gains are
    // marked for recomputing only when the target, as the block clamps it,
    // really moves (final review of #23).
    void setPiece(int i, const piece::PieceSection& p) {
        if (i < 0 || i >= piece::kSections) return;
        const piece::PieceSection was = piece_[0].target(i);
        for (auto& b : piece_) b.setTarget(i, p);
        const piece::PieceSection& now = piece_[0].target(i);
        if (now.on != was.on || now.type != was.type || now.hz != was.hz || now.q != was.q ||
            now.gainDb != was.gainDb)
            gainsDirty_ = true;
    }
    void setSub(bool on, double hz) { for (auto& s : sub_) s.set(on, hz); }
    void setAnalyser(bool on, Tap tap) {
        if (on && (!analyserOn_ || tap != tap_)) { analyser_.reset(); chunkFill_ = 0; }
        analyserOn_ = on;
        tap_ = tap;
    }

    double cut() const { return cutSmooth_; }
    st::Bell bell() const { return bell_; }
    st::Body body() const { return body_; }
    Test test() const { return test_; }
    bool bypass() const { return bypass_; }
    // FLAT's gains as targets (linear), and where the switch stands: 0 the
    // corrected chain, 1 FLAT.
    flat::Gains flatGains() const { return {gwT_, gfT_}; }
    double flatMix() const { return mix_; }
    // How many times the gains were computed: a real-time cost to watch (the
    // processor re-sends every target on every block).
    long flatComputations() const { return flatComputations_; }
    const sections::Set& calibration(Block b) const {
        return b == Block::Difference ? diff_.current() : common_[0].current();
    }
    bool pieceOn() const { return piece_[0].anyOn(); }
    bool subOn() const { return sub_[0].on(); }
    double subHz() const { return sub_[0].targetHz(); }
    bool analyserOn() const { return analyserOn_; }

    // Audio thread, relaxed stores (seam_decoder_analyser.h, Levels).
    void publishLevels(Levels& L) const {
        float lv[4][strx::kNumBands];
        analyser_.levelsDb(lv);
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < strx::kNumBands; ++i) L.db[c][i].store(lv[c][i], std::memory_order_relaxed);
        L.count.store(analyser_.count(), std::memory_order_relaxed);
        L.tap.store((int)tap_, std::memory_order_relaxed);
        L.fresh.store(true, std::memory_order_release);
    }

    // in: ACN a0..a3; out: LFU, RFD, RBU, LBD. In place is safe: each
    // sample's four inputs are read before its outputs are written.
    template <typename T>
    void process(const T* const in[4], T* const out[4], int numSamples) {
        for (int i = 0; i < numSamples; ++i) {
            if (counter_ == 0) {
                step();
                counter_ = kBlock;
            }
            --counter_;

            const double a[4] = {(double)in[0][i], (double)in[1][i], (double)in[2][i], (double)in[3][i]};
            double r[4];
            const int t = (int)test_;
            if (t == 0) {
                for (int c = 0; c < 4; ++c) r[c] = a[c];
            } else {
                // test 1..4 = W, X, Y, Z -> ACN 0, 3, 1, 2 (bastooge_dsp.h)
                static constexpr int kAcn[5] = {0, 0, 3, 1, 2};
                for (int c = 0; c < 4; ++c) r[c] = 0.0;
                r[kAcn[t]] = 2.0 * a[0];
            }

            const double wp = wAp_.tick(wBell_.tick(r[0]));
            const double w = diff_.tick(wp);          // corrected
            const double wF = gw_ * wp;               // FLAT
            double d[3];
            for (int c = 0; c < 3; ++c) d[c] = dip_[c][1].tick(dip_[c][0].tick(r[c + 1]));

            const double target = bypass_ ? 1.0 : 0.0;
            if (mix_ < target) mix_ = std::min(target, mix_ + mixStep_);
            else if (mix_ > target) mix_ = std::max(target, mix_ - mixStep_);

            if (analyserOn_) {
                // W, X, Y, Z from ACN W, Y, Z, X.
                const bool in0 = tap_ == Tap::Input;
                chunk_[0][chunkFill_] = in0 ? r[0] : (mix_ < 0.5 ? w : wF);
                chunk_[1][chunkFill_] = in0 ? r[3] : d[2];
                chunk_[2][chunkFill_] = in0 ? r[1] : d[0];
                chunk_[3][chunkFill_] = in0 ? r[2] : d[1];
                if (++chunkFill_ == kChunk) flushChunk();
            }

            double o[4], oF[4];
            bamodulex::decode(w, d[0], d[1], d[2], o);
            bamodulex::decode(wF, d[0], d[1], d[2], oF);
            for (int f = 0; f < 4; ++f) {
                const double p = piece_[f].tick(common_[f].tick(o[f]));
                const double q = gf_ * oF[f];
                const double y = mix_ == 0.0 ? p : mix_ == 1.0 ? q : (1.0 - mix_) * p + mix_ * q;
                out[f][i] = (T)sub_[f].tick(y);
            }
        }
        if (analyserOn_ && chunkFill_ > 0) flushChunk();
    }

private:
    static constexpr int kBlock = 16;
    static constexpr int kChunk = 64;
    static constexpr double kTauSeconds = 0.020;
    static constexpr double kFlatFadeSeconds = 0.050;

    void step() {
        bool moved = false;
        if (cutSmooth_ != cutTarget_) {
            cutSmooth_ += alpha_ * (cutTarget_ - cutSmooth_);
            if (std::fabs(cutTarget_ - cutSmooth_) < 1e-4) cutSmooth_ = cutTarget_;
            moved = true;
        }
        if (beta_ != 1.0) {
            beta_ += alpha_ * (1.0 - beta_);
            if (1.0 - beta_ < 1e-4) { beta_ = 1.0; oldBody_ = body_; }
            moved = true;
        }
        if (moved) design();
        if (gainsDirty_) computeGains();
        gw_ = glide(gw_, gwT_);
        gf_ = glide(gf_, gfT_);
    }

    double glide(double x, double t) const {
        if (x == t) return x;
        x += alpha_ * (t - x);
        return std::fabs(t - x) < 1e-9 * std::fabs(t) ? t : x;
    }

    // From the targets, so a glide in progress never changes FLAT's level.
    void computeGains() {
        piece::PieceSection pc[piece::kSections];
        for (int i = 0; i < piece::kSections; ++i) pc[i] = piece_[0].target(i);
        const flat::Gains g = flat::gains(diffT_, commonT_, pc, st::bodyBell(body_, cutTarget_), cutTarget_, fs_);
        gwT_ = g.w;
        gfT_ = g.f;
        gainsDirty_ = false;
        ++flatComputations_;
    }

    st::Bell currentBell() const {
        const st::Bell b = st::bodyBell(body_, cutSmooth_);
        if (beta_ == 1.0) return b;
        const st::Bell a = st::bodyBell(oldBody_, cutSmooth_);
        st::Bell m;
        m.f0 = std::exp((1.0 - beta_) * std::log(a.f0) + beta_ * std::log(b.f0));
        m.q = (1.0 - beta_) * a.q + beta_ * b.q;
        m.gainDb = (1.0 - beta_) * a.gainDb + beta_ * b.gainDb;
        return m;
    }

    // The calls and their order are BASTOOGE's Engine::design.
    void design() {
        bell_ = currentBell();
        const double q = std::sqrt(0.5);
        wBell_.design(fs_, Svf::Type::Bell, bell_.f0, bell_.q, bell_.gainDb);
        wAp_.design(fs_, Svf::Type::Allpass, cutSmooth_, q);
        for (auto& dc : dip_) for (auto& s : dc) s.design(fs_, Svf::Type::Highpass, cutSmooth_, q);
    }

    void flushChunk() {
        const double* p[4] = {chunk_[0], chunk_[1], chunk_[2], chunk_[3]};
        analyser_.process(p, chunkFill_);
        chunkFill_ = 0;
    }

    double fs_ = 48000.0;
    double cutTarget_ = st::kMk2gCutDefault, cutSmooth_ = st::kMk2gCutDefault;
    double alpha_ = 0.0, beta_ = 1.0;
    int counter_ = 0;
    bool bypass_ = false;
    sections::Set diffT_, commonT_;          // the blocks' targets, sanitised
    double gwT_ = 1.0, gfT_ = 1.0, gw_ = 1.0, gf_ = 1.0;
    bool gainsDirty_ = true;
    long flatComputations_ = 0;
    double mix_ = 0.0, mixStep_ = 1.0 / (0.050 * 48000.0);
    Test test_ = Test::Normal;
    st::Body body_ = st::Body::Stone, oldBody_ = st::Body::Stone;
    st::Bell bell_ = st::bodyBell(st::Body::Stone, st::kMk2gCutDefault);
    Svf wBell_, wAp_;
    Svf dip_[3][2];              // ACN 1, 2, 3: two high-passes in series
    sections::CalBlock diff_;
    sections::CalBlock common_[4];
    piece::PieceBlock piece_[4];
    subhp::SubHighpass sub_[4];

    bool analyserOn_ = false;
    Tap tap_ = Tap::Input;
    FourBands analyser_;
    double chunk_[4][kChunk] = {};
    int chunkFill_ = 0;
};

} // namespace Seam::decoder
