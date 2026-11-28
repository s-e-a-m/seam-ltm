// seam_decoder.h: the whole decoder chain of the STONE family (plan 3 of the
// hub). The first case is the spec's: with the mk2g model and the blocks
// empty, the engine is BASTOOGE sample for sample.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_decoder.h"
#include "bastooge_dsp.h"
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
}

TEST_CASE("engine: mk2g with empty blocks is BASTOOGE") {
    const int n = 48000;
    for (double cut : {100.0, 160.0, 250.0})
        for (int t = 0; t <= 4; ++t)
            for (int by = 0; by <= 1; ++by) {
                dec::Engine a; bastooge::Engine b;
                a.setBody(st::Body::Mk2g); a.setCut(cut); a.setTest((dec::Test)t); a.setBypass(by);
                b.setCut(cut); b.setTest((bastooge::Test)t); b.setBypass(by);
                a.prepare(48000.0); b.prepare(48000.0);
                Bufs x(n), y(n);
                x.noise(17u + t); y.in[0] = x.in[0]; y.in[1] = x.in[1]; y.in[2] = x.in[2]; y.in[3] = x.in[3];
                runBlocks(a, x, n, 512, cut, 250.0 - (cut - 100.0), n / 2);
                runBlocks(b, y, n, 512, cut, 250.0 - (cut - 100.0), n / 2);
                INFO("cut " << cut << " test " << t << " bypass " << by);
                CHECK(a.cut() == 250.0 - (cut - 100.0));   // the automation ran and settled
                bool same = true;
                for (int c = 0; c < 4 && same; ++c)
                    for (int i = 0; i < n; ++i) if (x.out[c][i] != y.out[c][i]) { same = false; break; }
                CHECK(same);
            }
}

TEST_CASE("engine: bypass removes calibration and piece, not the sub") {
    const int n = 24000;
    dec::Engine a; bastooge::Engine b;
    a.setBody(st::Body::Mk2g); a.setBypass(true);
    a.setCalibration(dec::Block::Common, one(sections::Type::Peak, 1516.0, 2.0, -4.0));
    a.setCalibration(dec::Block::Difference, one(sections::Type::Peak, 300.0, 1.5, 2.0));
    piece::PieceSection p; p.on = true; p.hz = 3150.0; p.q = 4.0; p.gainDb = -3.0;
    a.setPiece(0, p);
    a.setSub(true, 80.0);
    b.setBypass(true);
    a.prepare(48000.0); b.prepare(48000.0);
    subhp::SubHighpass s[4];
    for (auto& f : s) { f.set(true, 80.0); f.prepare(48000.0); }
    Bufs x(n), y(n);
    x.noise(5); for (int c = 0; c < 4; ++c) y.in[c] = x.in[c];
    runBlocks(a, x, n, 256); runBlocks(b, y, n, 256);
    bool same = true;
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < n; ++i) if (x.out[c][i] != s[c].tick(y.out[c][i])) same = false;
    CHECK(same);
    CHECK(a.calibration(dec::Block::Common).count == 1);
    CHECK(a.pieceOn());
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
