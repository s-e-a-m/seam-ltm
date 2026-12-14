// seam_decoder.h: the whole decoder chain of the STONE family (plan 3 of the
// hub). The first case is the spec's: with the mk2g model and the blocks
// empty, the engine is BASTOOGE sample for sample.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_decoder.h"
#include "bastooge_dsp.h"
#include "seam_fit.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace Seam;
namespace dec = Seam::decoder;

namespace {
struct Bufs {
    std::vector<double> in[4], out[4];
    explicit Bufs(int n) { for (auto& b : in) b.assign(n, 0.0); for (auto& b : out) b.assign(n, 0.0); }
    void noise(uint32_t seed) {
        for (auto& b : in) for (auto& v : b) { seed = seed * 1664525u + 1013904223u; v = (double)(seed >> 8) / 8388608.0 - 1.0; }
    }
};

template <class E>
void runBlocks(E& e, Bufs& b, int n, int block, double cutFrom = -1, double cutTo = -1, int cutAt = -1) {
    for (int i0 = 0; i0 < n; i0 += block) {
        if (cutAt >= i0 && cutAt < i0 + block) e.setCut(cutTo);   // the block holding cutAt
        const int m = std::min(block, n - i0);
        const double* in[4] = {b.in[0].data() + i0, b.in[1].data() + i0, b.in[2].data() + i0, b.in[3].data() + i0};
        double* out[4] = {b.out[0].data() + i0, b.out[1].data() + i0, b.out[2].data() + i0, b.out[3].data() + i0};
        e.process(in, out, m);
    }
    (void)cutFrom;
}

sections::Set one(sections::Type t, double hz, double q, double g) {
    sections::Set s; s.count = 1; s.s[0] = {t, hz, q, g}; return s;
}

// Pink noise for the level tests: an LCG per channel, each with its own seed,
// through Paul Kellet's refined pinking filter (within 0.05 dB of -3 dB/oct
// from 9 Hz to Nyquist at 44.1 kHz). Test-local: the level match needs pink,
// not the suite's generator.
struct Pink {
    uint32_t x; double b[7] = {};
    explicit Pink(uint32_t seed) : x(seed) {}
    double tick() {
        x = x * 1664525u + 1013904223u;
        const double w = (double)(x >> 8) / 8388608.0 - 1.0;
        b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759;
        b[2] = 0.96900 * b[2] + w * 0.1538520; b[3] = 0.86650 * b[3] + w * 0.3104856;
        b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
        const double y = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
        b[6] = w * 0.115926;
        return 0.1 * y;
    }
};

// The LEAP preset of 2026-11-19 as a common block, normalised as the fit does.
sections::Set leap() {
    const fit::Section f[5] = {{2, 65.5, 0.7, -15.0}, {1, 111.0, 2.0, -3.0}, {1, 406.0, 2.0, -2.0},
                               {1, 1516.0, 2.0, -4.0}, {3, 16000.0, 0.7, 18.0}};
    sections::Set s; s.count = 5;
    for (int i = 0; i < 5; ++i) s.s[i] = {(sections::Type)f[i].type, f[i].hz, f[i].q, f[i].gainDb};
    s.gainDb = fit::headroomDb(f, 5, 48000.0);
    return s;
}

double rms(const std::vector<double>& v, int from, int to) {
    double a = 0.0;
    for (int i = from; i < to; ++i) a += v[i] * v[i];
    return std::sqrt(a / (to - from));
}
// The power in the audible band, as the suite measures it: the sum of strx's
// 31 third-octave bands (20 Hz - 20 kHz), each a mean square over [from, to).
// FLAT matches the level on this band (the design's 20 Hz - 20 kHz grid);
// above 20 kHz a calibration may boost what nobody hears (LEAP: +18 dB at
// 16 kHz keeps rising), and a full-band RMS would count it.
double bandPower(const std::vector<double>& v, int from, int to, double fs) {
    double total = 0.0;
    for (int b = 0; b < strx::kNumBands; ++b) {
        strx::Bandpass6e bp; bp.design(strx::bandFl(b), strx::bandFu(b, fs), fs);
        double a = 0.0;
        for (int i = 0; i < to; ++i) { const double y = bp.process(v[i]); if (i >= from) a += y * y; }
        total += a / (to - from);
    }
    return total;
}
double maxStep(const std::vector<double>& v, int from, int to) {
    double m = 0.0;
    for (int i = std::max(1, from); i < to; ++i) m = std::max(m, std::fabs(v[i] - v[i - 1]));
    return m;
}
}

TEST_CASE("engine: mk2g with empty blocks is BASTOOGE") {
    const int n = 48000;
    for (double cut : {100.0, 160.0, 250.0})
        for (int t = 0; t <= 4; ++t)
            for (int by = 0; by <= 1; ++by) {
                dec::Engine a; bastooge::Engine b;
                // FLAT keeps the bell, the all-pass and the high-passes, and with
                // nothing to remove its gains are exactly 1: FLAT on or off, it is
                // BASTOOGE with its bypass off (#23).
                a.setBody(st::Body::Mk2g); a.setCut(cut); a.setTest((dec::Test)t); a.setBypass(by);
                b.setCut(cut); b.setTest((bastooge::Test)t); b.setBypass(false);
                a.prepare(48000.0); b.prepare(48000.0);
                Bufs x(n), y(n);
                x.noise(17u + t); y.in[0] = x.in[0]; y.in[1] = x.in[1]; y.in[2] = x.in[2]; y.in[3] = x.in[3];
                runBlocks(a, x, n, 512, cut, 250.0 - (cut - 100.0), n / 2);
                runBlocks(b, y, n, 512, cut, 250.0 - (cut - 100.0), n / 2);
                INFO("cut " << cut << " test " << t << " flat " << by);
                CHECK(a.cut() == 250.0 - (cut - 100.0));   // the automation ran and settled
                bool same = true;
                for (int c = 0; c < 4 && same; ++c)
                    for (int i = 0; i < n; ++i) if (x.out[c][i] != y.out[c][i]) { same = false; break; }
                CHECK(same);
            }
}

TEST_CASE("engine: FLAT with nothing to remove is the corrected chain") {
    const int n = 24000;
    dec::Engine a, b;
    for (auto* e : {&a, &b}) { e->setBody(st::Body::Stone); e->setSub(true, 80.0); }
    a.setBypass(true);
    a.prepare(48000.0); b.prepare(48000.0);
    Bufs x(n), y(n);
    x.noise(5); for (int c = 0; c < 4; ++c) y.in[c] = x.in[c];
    runBlocks(a, x, n, 256); runBlocks(b, y, n, 256);
    bool same = true;
    for (int c = 0; c < 4; ++c) if (x.out[c] != y.out[c]) same = false;
    CHECK(same);
}

TEST_CASE("engine: FLAT keeps the level on pink noise") {
    const double fs = 48000.0;
    const int n = 2 * 48000, from = 24000;
    struct Case { const char* name; sections::Set common, diff; bool piece; };
    sections::Set tilt = one(sections::Type::LowShelf, 65.5, 0.7, -15.0);
    sections::Set diff = one(sections::Type::Peak, 300.0, 1.5, 2.0); diff.gainDb = -1.5;
    const Case cases[3] = {{"leap", leap(), diff, false}, {"tilt", tilt, sections::Set{}, false},
                           {"leap+piece", leap(), diff, true}};
    Bufs src(n);
    for (int c = 0; c < 4; ++c) { Pink p(101u + 7919u * c); for (auto& v : src.in[c]) v = p.tick(); }
    for (const Case& k : cases) {
        dec::Engine on, off;
        for (auto* e : {&on, &off}) {
            e->setBody(st::Body::Stone); e->setCut(160.0);
            e->setCalibration(dec::Block::Common, k.common);
            e->setCalibration(dec::Block::Difference, k.diff);
            if (k.piece) { piece::PieceSection p; p.on = true; p.hz = 3150.0; p.q = 4.0; p.gainDb = -3.0; e->setPiece(0, p); }
        }
        on.setBypass(true);
        on.prepare(fs); off.prepare(fs);
        Bufs a(n), b(n);
        for (int c = 0; c < 4; ++c) { a.in[c] = src.in[c]; b.in[c] = src.in[c]; }
        runBlocks(on, a, n, 512); runBlocks(off, b, n, 512);
        for (int f = 0; f < 4; ++f) {
            const double d = 10.0 * std::log10(bandPower(a.out[f], from, n, fs) / bandPower(b.out[f], from, n, fs));
            MESSAGE(k.name << " face " << f << ": FLAT - corrected = " << d << " dB");
            CHECK(std::fabs(d) < 0.5);
        }
    }
}

TEST_CASE("engine: the toggle crossfades without a click") {
    const double fs = 48000.0;
    const int n = (int)(1.4 * fs);
    dec::Engine e;
    e.setBody(st::Body::Stone); e.setCut(160.0);
    e.setCalibration(dec::Block::Common, leap());
    e.prepare(fs);
    Bufs x(n);
    for (int i = 0; i < n; ++i) x.in[0][i] = 0.5 * std::sin(2.0 * M_PI * 1000.0 * i / fs);
    const int b = 64;
    const int on1 = (int)(0.5 * fs) / b * b, off1 = (int)(1.0 * fs) / b * b, on2 = off1 + (int)(0.020 * fs) / b * b;
    for (int i0 = 0; i0 < n; i0 += b) {
        if (i0 == on1 || i0 == on2) e.setBypass(true);
        if (i0 == off1) e.setBypass(false);
        const double* in[4] = {x.in[0].data() + i0, x.in[1].data() + i0, x.in[2].data() + i0, x.in[3].data() + i0};
        double* out[4] = {x.out[0].data() + i0, x.out[1].data() + i0, x.out[2].data() + i0, x.out[3].data() + i0};
        e.process(in, out, b);
    }
    for (int f = 0; f < 4; ++f) {
        const double ref = std::max(maxStep(x.out[f], (int)(0.3 * fs), on1), maxStep(x.out[f], (int)(0.8 * fs), off1));
        INFO("face " << f);
        CHECK(maxStep(x.out[f], on1, (int)(0.7 * fs)) <= 1.5 * ref);
        CHECK(maxStep(x.out[f], off1, n) <= 1.5 * ref);
    }
}

TEST_CASE("engine: FLAT keeps the dipole high-pass") {
    const double fs = 48000.0;
    const int n = 48000, from = 24000;
    double level[2];
    const double hz[2] = {30.0, 1000.0};
    for (int k = 0; k < 2; ++k) {
        dec::Engine e; e.setBody(st::Body::Stone); e.setCut(160.0); e.setBypass(true); e.prepare(fs);
        Bufs x(n);
        for (int i = 0; i < n; ++i) x.in[3][i] = 0.5 * std::sin(2.0 * M_PI * hz[k] * i / fs);   // ACN 3 = X
        runBlocks(e, x, n, 256);
        level[k] = rms(x.out[0], from, n);
    }
    CHECK(20.0 * std::log10(level[0] / level[1]) < -20.0);
}

TEST_CASE("engine: a calibration change under FLAT glides the gain") {
    const double fs = 48000.0;
    const int n = 48000, period = 48;   // 1 kHz: one period is 48 samples
    dec::Engine e; e.setBody(st::Body::Stone); e.setBypass(true); e.prepare(fs);
    Bufs x(n);
    for (int i = 0; i < n; ++i) x.in[0][i] = 0.5 * std::sin(2.0 * M_PI * 1000.0 * i / fs);
    const int at = n / 2 / period * period;
    sections::Set g; g.gainDb = -12.0;
    for (int i0 = 0; i0 < n; i0 += period) {
        if (i0 == at) e.setCalibration(dec::Block::Common, g);
        const double* in[4] = {x.in[0].data() + i0, x.in[1].data() + i0, x.in[2].data() + i0, x.in[3].data() + i0};
        double* out[4] = {x.out[0].data() + i0, x.out[1].data() + i0, x.out[2].data() + i0, x.out[3].data() + i0};
        e.process(in, out, period);
    }
    CHECK(std::fabs(e.flatGains().f - std::pow(10.0, -12.0 / 20.0)) < 1e-12);
    double worst = 0.0;
    for (int i0 = at - 4 * period; i0 + 2 * period <= n; i0 += period) {
        const double a = rms(x.out[0], i0, i0 + period), b = rms(x.out[0], i0 + period, i0 + 2 * period);
        worst = std::max(worst, std::fabs(20.0 * std::log10(b / a)));
    }
    CHECK(worst < 1.0);
    // It did get there: about 12 dB down at the end.
    CHECK(std::fabs(20.0 * std::log10(rms(x.out[0], n - period, n) / rms(x.out[0], at - period, at)) + 12.0) < 0.1);
}

TEST_CASE("engine: body change glides") {
    dec::Engine e; e.setBody(st::Body::Mk2g); e.prepare(48000.0);
    Bufs x(16);
    const double from = st::mk2gBell(160.0).gainDb, to = st::stoneBell(160.0).gainDb;
    CHECK(e.bell().gainDb == from);
    e.setBody(st::Body::Stone);
    double prev = e.bell().gainDb, worst = 0.0;
    for (int k = 0; k < (int)(0.150 * 48000 / 16); ++k) {
        runBlocks(e, x, 16, 16);
        worst = std::max(worst, std::fabs(e.bell().gainDb - prev));
        prev = e.bell().gainDb;
    }
    CHECK(std::fabs(e.bell().gainDb - to) < 0.01);
    CHECK(worst < 0.05);
    CHECK(worst > 0.0);
    CHECK(e.body() == st::Body::Stone);
    for (int k = 0; k < 600; ++k) runBlocks(e, x, 16, 16);
    CHECK(e.bell().gainDb == to);
}

TEST_CASE("engine: the analyser costs no samples") {
    const int n = 9600;
    Bufs ref(n); ref.noise(9);
    dec::Engine a; a.prepare(48000.0); runBlocks(a, ref, n, 128);
    for (int tap = 0; tap <= 1; ++tap) {
        Bufs x(n); for (int c = 0; c < 4; ++c) x.in[c] = ref.in[c];
        dec::Engine e; e.setAnalyser(true, (dec::Tap)tap); e.prepare(48000.0); runBlocks(e, x, n, 128);
        bool same = true;
        for (int c = 0; c < 4; ++c) for (int i = 0; i < n; ++i) if (x.out[c][i] != ref.out[c][i]) same = false;
        CHECK(same);
    }
}

TEST_CASE("engine: the matrix tap sees the dipole high-pass") {
    const int n = 3 * 48000;
    float lv[2];
    for (int tap = 0; tap <= 1; ++tap) {
        dec::Engine e; e.setCut(160.0); e.setAnalyser(true, (dec::Tap)tap); e.prepare(48000.0);
        Bufs x(n);
        for (int i = 0; i < n; ++i) x.in[3][i] = 0.5 * std::sin(2.0 * M_PI * 50.0 * i / 48000.0);  // ACN 3 = X
        runBlocks(e, x, n, 256);
        dec::Levels L; e.publishLevels(L);
        CHECK(L.tap.load() == tap);
        int b50 = 0;
        for (int i = 0; i < strx::kNumBands; ++i) if (std::fabs(strx::bandFc(i) - 50.0) < 1.0) b50 = i;
        lv[tap] = L.db[1][b50].load();     // W, X, Y, Z: X is 1
        CHECK(L.db[0][b50].load() == -200.0f);
    }
    CHECK(lv[1] < lv[0] - 20.0f);
}

// The processor hands the eight piece sections over on every block; the
// gains must be recomputed only when a target really moves (final review of
// #23: otherwise flat::gains ran on every block, about 50 us each).
TEST_CASE("engine: the flat gains are computed only when a target moves") {
    dec::Engine e; e.setBody(st::Body::Stone);
    piece::PieceSection p; p.on = true; p.hz = 3150.0; p.q = 4.0; p.gainDb = -3.0;
    e.setPiece(0, p);
    for (int i = 1; i < piece::kSections; ++i) e.setPiece(i, piece::PieceSection{});
    e.prepare(48000.0);
    Bufs x(64);
    runBlocks(e, x, 64, 64);
    const long before = e.flatComputations();
    for (int k = 0; k < 10; ++k) {
        e.setPiece(0, p);
        for (int i = 1; i < piece::kSections; ++i) e.setPiece(i, piece::PieceSection{});
        e.setCut(st::kMk2gCutDefault);
        runBlocks(e, x, 64, 64);
    }
    CHECK(e.flatComputations() == before);
    p.gainDb = -4.0;
    e.setPiece(0, p);
    runBlocks(e, x, 64, 64);
    CHECK(e.flatComputations() == before + 1);
}
