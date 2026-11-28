//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder.h — the decoder engine of the STONE family
//
// FAUST REFERENCE (seam.st.lib):
//   stt.bastone(body, fc, test, bypass, diff, common, piece, subon, subhz)
//     = selector(test)
//       : W  -> bell(body_bell(body, fc)) -> ap(fc) -> sections(diff)
//         XYZ -> hp(fc) -> hp(fc)                         [bypass: dry]
//       : sam.bamodulex
//       : per face sections(common) : sections(piece)     [bypass: dry]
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
// Bypass, as in BASTOOGE and the Faust select2, keeps every filter running
// and chooses the output: it removes the bell, the all-pass, the dipole
// high-passes, the difference, common and piece/room blocks, and keeps the
// matrix and the sub high-pass, which belongs to the system (a subwoofer),
// not to the correction.
//
// What moves, and how (choices, not in the Faust, which is static):
//   - the cut: BASTOOGE's one-pole of 20 ms, stepped every 16 samples;
//   - the body: a weight from the old body's bell to the new one's, by the
//     same one-pole, f0 in log and Q and gain linearly; settled, the bell is
//     bodyBell(body, cut) itself, so the mk2g path stays bit-equal to
//     BASTOOGE through cut automation;
//   - calibration: CalBlock's 50 ms crossfade (seam_sections.h);
//   - piece/room: gliding sections (seam_piece.h);
//   - sub high-pass: a 20 ms crossfade on/off (seam_subhp.h).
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
    }
    void setCut(double fcHz) {
        cutTarget_ = std::max(st::kMk2gCutMin, std::min(st::kMk2gCutMax, fcHz));
    }
    void setBypass(bool on) { bypass_ = on; }
    void setTest(Test t) {
        const int v = (int)t;
        test_ = (v >= 0 && v <= 4) ? t : Test::Normal;
    }
    void setCalibration(Block b, const sections::Set& s) {
        if (b == Block::Difference) diff_.setTarget(s);
        else for (auto& c : common_) c.setTarget(s);
    }
    void setPiece(int i, const piece::PieceSection& p) { for (auto& b : piece_) b.setTarget(i, p); }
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

            const double wf = diff_.tick(wAp_.tick(wBell_.tick(r[0])));
            double df[3];
            for (int c = 0; c < 3; ++c) df[c] = dip_[c][1].tick(dip_[c][0].tick(r[c + 1]));
            const double w = bypass_ ? r[0] : wf;
            double d[3];
            for (int c = 0; c < 3; ++c) d[c] = bypass_ ? r[c + 1] : df[c];

            if (analyserOn_) {
                // W, X, Y, Z from ACN W, Y, Z, X.
                const bool in0 = tap_ == Tap::Input;
                chunk_[0][chunkFill_] = in0 ? r[0] : w;
                chunk_[1][chunkFill_] = in0 ? r[3] : d[2];
                chunk_[2][chunkFill_] = in0 ? r[1] : d[0];
                chunk_[3][chunkFill_] = in0 ? r[2] : d[1];
                if (++chunkFill_ == kChunk) flushChunk();
            }

            double o[4];
            bamodulex::decode(w, d[0], d[1], d[2], o);
            for (int f = 0; f < 4; ++f) {
                const double p = piece_[f].tick(common_[f].tick(o[f]));
                out[f][i] = (T)sub_[f].tick(bypass_ ? o[f] : p);
            }
        }
        if (analyserOn_ && chunkFill_ > 0) flushChunk();
    }

private:
    static constexpr int kBlock = 16;
    static constexpr int kChunk = 64;
    static constexpr double kTauSeconds = 0.020;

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
