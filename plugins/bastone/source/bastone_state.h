//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — the parameters between the threads, the calibration
// mailbox, and the state
//
// Parameters live in atomics, as in BASTOOGE (bastooge_state.h): process()
// stores what the host's queue brings, setState stores a recalled preset from
// the UI thread, and the audio thread reads them into the engine every block.
//
// The calibration is not a parameter (spec, Design 6: calibration sections
// are state only, never automatable), and a set of sixteen sections cannot
// travel in one atomic. CalMailbox is a triple buffer: the UI thread writes a
// whole pair of sets (difference, common) into its back slot and swaps it
// with the middle one in one atomic exchange; the audio thread, when the
// middle is marked fresh, swaps it with its front slot and reads that. Neither
// side ever waits, and a set is never read half-written. The UI side also
// keeps the last pair it wrote, which is what getState saves: the state is
// what the operator set, not what the audio thread happened to hold.
//
// On disk: little-endian doubles, append-only (seam_state.h), 248 fields:
//   [0..7]    cut, test, bypass (FLAT, #23), body (1 S.T.ONE, 2 mk2g), stone (0..8),
//             sub on, sub Hz, analyser tap (0 Input, 1 Matrix)
//   [8..47]   8 piece/room sections x [on, type (1..3), Hz, Q, dB]
//   [48..112] difference block: count, then 16 x [type, Hz, Q, dB]
//   [113..177] common block: the same
// then plan 4's 70 (the fit, 2026-11-28):
//   [178] common block gain dB, [179] difference block gain dB
//   [180] fit low Hz, [181] fit high Hz, [182] room limit Hz
//   [183] difference data valid, [184] its body, [185] its cut Hz
//   [186..216] its R0 per band (dB), [217..247] each band valid
// The first three are BASTOOGE's, in BASTOOGE's order. A short blob keeps the
// defaults for the fields it lacks; every value is clamped on the way in, and
// the calibration passes through sections::sanitize, so nothing a broken
// blob holds can reach Svf::design. The difference data is what the
// difference block was fitted from (seam_decoder_exchange.h, DiffData), kept
// so that a moved cut or body refits the block without remeasuring; the hub
// ids of the applied proposals are session-scoped and are not stored.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_decoder.h"
#include "seam_decoder_exchange.h"
#include "seam_state.h"
#include "base/source/fstreamer.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Seam::bastone {

constexpr int kHeadFields = 8;
constexpr int kPieceFieldsPerSection = 5;
constexpr int kCalFields = 1 + 4 * sections::kMax;   // 65
constexpr int kPlan3Fields = kHeadFields + piece::kSections * kPieceFieldsPerSection + 2 * kCalFields;   // 178
constexpr int kFitFields = 2 + 3 + 3 + 2 * exchange::kBands;                                             // 70
constexpr int kStateFields = kPlan3Fields + kFitFields;
static_assert(kPlan3Fields == 178, "BASTONE state layout: append, never reorder");
static_assert(kStateFields == 248, "BASTONE state layout: append, never reorder");

// The fit settings (spec, Design 5): limits of the flat target and the room
// limit below which no section is narrower than a third of an octave.
constexpr double kFitLoMin = 20.0, kFitLoMax = 1000.0, kFitLoDefault = 63.0;
constexpr double kFitHiMin = 1000.0, kFitHiMax = 20000.0, kFitHiDefault = 16000.0;
constexpr double kRoomMin = 0.0, kRoomMax = 1000.0, kRoomDefault = 200.0;
constexpr double kR0Max = 60.0;

// What the difference block was fitted from, as the state keeps it. With no
// valid fit the body and cut still start inside the ranges readState clamps
// to (body 1..2, cut kCutMin..kCutMax), so a fresh instance's save, load,
// save is byte-identical (#23). Set here, not in the shared exchange::DiffData,
// so the receiver is untouched.
struct FitData {
    exchange::DiffData diff = fresh();
    bool diffValid = false;

private:
    static exchange::DiffData fresh() {
        exchange::DiffData d{};
        d.body = 1;
        d.cutHz = st::kMk2gCutDefault;   // kCutDefault, declared below
        return d;
    }
};

constexpr int kCalDifference = 0, kCalCommon = 1;    // index in a pair of sets

constexpr double kCutMin = st::kMk2gCutMin, kCutMax = st::kMk2gCutMax, kCutDefault = st::kMk2gCutDefault;
constexpr int kTestSteps = 4, kBodySteps = 1, kStoneSteps = 8, kTapSteps = 1, kTypeSteps = 2;

// ── normalized <-> plain, shared by the processor's parameters ─────────────
inline double logFromNormalized(double n, double lo, double hi, double def) {
    if (!(n == n)) return def;
    n = std::clamp(n, 0.0, 1.0);
    return lo * std::pow(hi / lo, n);
}
inline double logToNormalized(double v, double lo, double hi, double def) {
    if (!(v == v)) v = def;
    v = std::clamp(v, lo, hi);
    return std::log(v / lo) / std::log(hi / lo);
}
inline double linFromNormalized(double n, double lo, double hi, double def) {
    if (!(n == n)) return def;
    return lo + (hi - lo) * std::clamp(n, 0.0, 1.0);
}
inline double linToNormalized(double v, double lo, double hi, double def) {
    if (!(v == v)) v = def;
    return (std::clamp(v, lo, hi) - lo) / (hi - lo);
}
// The SDK's reading of a list parameter (futils.h FromNormalized): equal bins
// of 1/(steps+1), the last closed at 1; anything else is entry 0.
inline int listFromNormalized(double n, int steps) {
    if (!(n >= 0.0 && n <= 1.0)) return 0;
    return std::min(steps, (int)(n * (steps + 1)));
}
inline double listToNormalized(int i, int steps) { return (double)std::clamp(i, 0, steps) / steps; }

// A stored value to a valid index, NaN and out-of-range to `def`.
inline int indexOf(double v, int lo, int hi, int def) {
    if (!(v >= lo - 0.5 && v < hi + 0.5)) return def;
    return (int)std::lround(v);
}
inline double clampOr(double v, double lo, double hi, double def) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : def;
}

inline st::Body bodyFromIndex(int i) { return i == 1 ? st::Body::Mk2g : st::Body::Stone; }
inline int bodyToIndex(st::Body b) { return b == st::Body::Mk2g ? 1 : 0; }

// ── the parameters between the threads ─────────────────────────────────────
class ParamBox {
public:
    void storeCut(double hz)       { cut_.store(clampOr(hz, kCutMin, kCutMax, kCutDefault)); }
    void storeTest(decoder::Test t) { test_.store(indexOf((double)(int)t, 0, 4, 0)); }
    void storeBypass(bool on)      { bypass_.store(on); }
    void storeBody(st::Body b)     { body_.store(b == st::Body::Mk2g ? 2 : 1); }
    void storeStone(int s)         { stone_.store(indexOf((double)s, 0, 8, 0)); }
    void storeSubOn(bool on)       { subOn_.store(on); }
    void storeSubHz(double hz)     { subHz_.store(clampOr(hz, subhp::kHzMin, subhp::kHzMax, subhp::kHzDefault)); }
    void storeTap(decoder::Tap t)  { tap_.store(t == decoder::Tap::Matrix ? 1 : 0); }
    void storeFitLo(double hz)     { fitLo_.store(clampOr(hz, kFitLoMin, kFitLoMax, kFitLoDefault)); }
    void storeFitHi(double hz)     { fitHi_.store(clampOr(hz, kFitHiMin, kFitHiMax, kFitHiDefault)); }
    void storeRoom(double hz)      { room_.store(clampOr(hz, kRoomMin, kRoomMax, kRoomDefault)); }
    void storePiece(int i, const piece::PieceSection& p) {
        if (i < 0 || i >= piece::kSections) return;
        Piece& q = piece_[i];
        q.on.store(p.on);
        q.type.store(indexOf((double)(uint32_t)p.type, 1, 3, 1));
        q.hz.store(clampOr(p.hz, piece::kHzMin, piece::kHzMax, piece::kDefaultHz[i]));
        q.q.store(clampOr(p.q, piece::kQMin, piece::kQMax, piece::kQDefault));
        q.gain.store(clampOr(p.gainDb, piece::kGainMin, piece::kGainMax, 0.0));
    }
    // One field at a time, as the host's queue brings them.
    void storePieceOn(int i, bool on)        { if (ok(i)) piece_[i].on.store(on); }
    void storePieceType(int i, int type)     { if (ok(i)) piece_[i].type.store(indexOf(type, 1, 3, 1)); }
    void storePieceHz(int i, double hz)      { if (ok(i)) piece_[i].hz.store(clampOr(hz, piece::kHzMin, piece::kHzMax, piece::kDefaultHz[i])); }
    void storePieceQ(int i, double q)        { if (ok(i)) piece_[i].q.store(clampOr(q, piece::kQMin, piece::kQMax, piece::kQDefault)); }
    void storePieceGain(int i, double g)     { if (ok(i)) piece_[i].gain.store(clampOr(g, piece::kGainMin, piece::kGainMax, 0.0)); }

    double cut() const          { return cut_.load(); }
    decoder::Test test() const  { return (decoder::Test)test_.load(); }
    bool bypass() const         { return bypass_.load(); }
    st::Body body() const       { return body_.load() == 2 ? st::Body::Mk2g : st::Body::Stone; }
    int stone() const           { return stone_.load(); }
    bool subOn() const          { return subOn_.load(); }
    double subHz() const        { return subHz_.load(); }
    decoder::Tap tap() const    { return tap_.load() == 1 ? decoder::Tap::Matrix : decoder::Tap::Input; }
    double fitLo() const        { return fitLo_.load(); }
    double fitHi() const        { return fitHi_.load(); }
    double room() const         { return room_.load(); }
    piece::PieceSection piece(int i) const {
        piece::PieceSection p;
        if (!ok(i)) return p;
        const Piece& q = piece_[i];
        p.on = q.on.load();
        p.type = (sections::Type)q.type.load();
        p.hz = q.hz.load(); p.q = q.q.load(); p.gainDb = q.gain.load();
        return p;
    }

private:
    static bool ok(int i) { return i >= 0 && i < piece::kSections; }
    struct Piece {
        std::atomic<bool> on{false};
        std::atomic<int> type{1};
        std::atomic<double> hz{1000.0}, q{piece::kQDefault}, gain{0.0};
    };
    struct Init {
        explicit Init(Piece* p) { for (int i = 0; i < piece::kSections; ++i) p[i].hz.store(piece::kDefaultHz[i]); }
    };

    std::atomic<double> cut_{kCutDefault};
    std::atomic<int> test_{0};
    std::atomic<bool> bypass_{false};
    std::atomic<int> body_{1};
    std::atomic<int> stone_{0};
    std::atomic<bool> subOn_{false};
    std::atomic<double> subHz_{subhp::kHzDefault};
    std::atomic<int> tap_{0};
    std::atomic<double> fitLo_{kFitLoDefault}, fitHi_{kFitHiDefault}, room_{kRoomDefault};
    Piece piece_[piece::kSections];
    Init init_{piece_};
};

// ── the calibration, from the UI thread to the audio thread ────────────────
class CalMailbox {
public:
    // UI thread. Both sets are sanitized here.
    void publish(const sections::Set s[2]) {
        ui_[0] = sections::sanitize(s[0]);
        ui_[1] = sections::sanitize(s[1]);
        slot_[back_][0] = ui_[0];
        slot_[back_][1] = ui_[1];
        back_ = mid_.exchange(back_ | kFresh, std::memory_order_acq_rel) & kIndex;
    }
    // Audio thread: true, and the newest pair, when one arrived since the last take.
    bool take(sections::Set out[2]) {
        if (!(mid_.load(std::memory_order_acquire) & kFresh)) return false;
        front_ = mid_.exchange(front_, std::memory_order_acq_rel) & kIndex;
        out[0] = slot_[front_][0];
        out[1] = slot_[front_][1];
        return true;
    }
    // UI thread: the pair last published, which getState saves.
    void last(sections::Set out[2]) const { out[0] = ui_[0]; out[1] = ui_[1]; }

private:
    static constexpr int kFresh = 4, kIndex = 3;
    sections::Set slot_[3][2];
    std::atomic<int> mid_{1};
    int back_ = 0;     // UI thread only
    int front_ = 2;    // audio thread only
    sections::Set ui_[2];
};

// ── the state ──────────────────────────────────────────────────────────────
inline void writeState(Steinberg::IBStream* state, const ParamBox& box, const sections::Set cal[2],
                       const FitData& fd = FitData{}) {
    Steinberg::IBStreamer s(state, kLittleEndian);
    s.writeDouble(box.cut());
    s.writeDouble((double)(int)box.test());
    s.writeDouble(box.bypass() ? 1.0 : 0.0);
    s.writeDouble((double)(int)box.body());
    s.writeDouble((double)box.stone());
    s.writeDouble(box.subOn() ? 1.0 : 0.0);
    s.writeDouble(box.subHz());
    s.writeDouble(box.tap() == decoder::Tap::Matrix ? 1.0 : 0.0);
    for (int i = 0; i < piece::kSections; ++i) {
        const piece::PieceSection p = box.piece(i);
        s.writeDouble(p.on ? 1.0 : 0.0);
        s.writeDouble((double)(uint32_t)p.type);
        s.writeDouble(p.hz);
        s.writeDouble(p.q);
        s.writeDouble(p.gainDb);
    }
    for (int b = 0; b < 2; ++b) {
        s.writeDouble((double)cal[b].count);
        for (int k = 0; k < sections::kMax; ++k) {
            const bool used = k < cal[b].count;
            const sections::Section& x = cal[b].s[k];
            s.writeDouble(used ? (double)(uint32_t)x.type : 0.0);
            s.writeDouble(used ? x.hz : 0.0);
            s.writeDouble(used ? x.q : 0.0);
            s.writeDouble(used ? x.gainDb : 0.0);
        }
    }
    s.writeDouble(cal[kCalCommon].gainDb);
    s.writeDouble(cal[kCalDifference].gainDb);
    s.writeDouble(box.fitLo());
    s.writeDouble(box.fitHi());
    s.writeDouble(box.room());
    s.writeDouble(fd.diffValid ? 1.0 : 0.0);
    s.writeDouble((double)fd.diff.body);
    s.writeDouble(fd.diff.cutHz);
    for (int i = 0; i < exchange::kBands; ++i) s.writeDouble(fd.diff.r0[i]);
    for (int i = 0; i < exchange::kBands; ++i) s.writeDouble(fd.diff.valid[i] ? 1.0 : 0.0);
}

// Returns how many fields the blob held; a missing field keeps its default.
inline int readState(Steinberg::IBStream* state, ParamBox& box, sections::Set cal[2], FitData* fdOut = nullptr) {
    double v[kStateFields];
    v[0] = kCutDefault; v[1] = 0.0; v[2] = 0.0; v[3] = 1.0; v[4] = 0.0;
    v[5] = 0.0; v[6] = subhp::kHzDefault; v[7] = 0.0;
    for (int i = 0; i < piece::kSections; ++i) {
        double* p = v + kHeadFields + kPieceFieldsPerSection * i;
        p[0] = 0.0; p[1] = 1.0; p[2] = piece::kDefaultHz[i]; p[3] = piece::kQDefault; p[4] = 0.0;
    }
    for (int k = kHeadFields + piece::kSections * kPieceFieldsPerSection; k < kStateFields; ++k) v[k] = 0.0;
    v[kPlan3Fields + 2] = kFitLoDefault; v[kPlan3Fields + 3] = kFitHiDefault; v[kPlan3Fields + 4] = kRoomDefault;
    v[kPlan3Fields + 6] = 1.0; v[kPlan3Fields + 7] = kCutDefault;
    const int n = Seam::readStateDoubles(state, v, kStateFields);

    box.storeCut(v[0]);
    box.storeTest((decoder::Test)indexOf(v[1], 0, 4, 0));
    box.storeBypass(v[2] >= 0.5);                   // a NaN compares false: off
    box.storeBody(indexOf(v[3], 1, 2, 1) == 2 ? st::Body::Mk2g : st::Body::Stone);
    box.storeStone(indexOf(v[4], 0, 8, 0));
    box.storeSubOn(v[5] >= 0.5);
    box.storeSubHz(v[6]);
    box.storeTap(v[7] >= 0.5 ? decoder::Tap::Matrix : decoder::Tap::Input);
    for (int i = 0; i < piece::kSections; ++i) {
        const double* p = v + kHeadFields + kPieceFieldsPerSection * i;
        piece::PieceSection s;
        s.on = p[0] >= 0.5;
        s.type = (sections::Type)indexOf(p[1], 1, 3, 1);
        s.hz = p[2]; s.q = p[3]; s.gainDb = p[4];
        box.storePiece(i, s);
    }
    for (int b = 0; b < 2; ++b) {
        const double* c = v + kHeadFields + piece::kSections * kPieceFieldsPerSection + kCalFields * b;
        sections::Set raw;
        raw.count = indexOf(std::isfinite(c[0]) ? std::clamp(c[0], 0.0, (double)sections::kMax) : 0.0,
                            0, sections::kMax, 0);
        for (int k = 0; k < raw.count; ++k) {
            const double* x = c + 1 + 4 * k;
            const int t = indexOf(x[0], 1, 3, 0);    // 0: dropped by sanitize
            raw.s[k] = {(sections::Type)t, x[1], x[2], x[3]};
        }
        raw.gainDb = v[kPlan3Fields + (b == kCalCommon ? 0 : 1)];   // sanitize: NaN to 0, clamped
        cal[b] = sections::sanitize(raw);
    }
    const double* f = v + kPlan3Fields;
    box.storeFitLo(f[2]);
    box.storeFitHi(f[3]);
    box.storeRoom(f[4]);
    if (fdOut) {
        FitData& fd = *fdOut;
        fd = FitData{};
        fd.diffValid = f[5] >= 0.5;
        fd.diff.body = indexOf(f[6], 1, 2, 1);
        fd.diff.cutHz = clampOr(f[7], kCutMin, kCutMax, kCutDefault);
        for (int i = 0; i < exchange::kBands; ++i) {
            const double r0 = f[8 + i];
            const bool ok = f[8 + exchange::kBands + i] >= 0.5 && std::isfinite(r0) && std::fabs(r0) <= kR0Max;
            fd.diff.valid[i] = ok ? 1 : 0;
            fd.diff.r0[i] = ok ? r0 : 0.0;
        }
    }
    return n;
}

} // namespace Seam::bastone
