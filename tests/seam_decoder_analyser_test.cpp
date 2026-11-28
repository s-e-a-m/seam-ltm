// seam_decoder_analyser.h: third-octave levels of W, X, Y, Z on strx's
// ISO 266 bands (plan 3 of the hub, the decoder engine).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_decoder_analyser.h"
#include <cmath>
#include <vector>

using namespace Seam::decoder;
namespace sx = Seam::strx;

static int bandOf(double hz) {
    int best = 0;
    for (int i = 1; i < sx::kNumBands; ++i)
        if (std::fabs(std::log(sx::bandFc(i) / hz)) < std::fabs(std::log(sx::bandFc(best) / hz))) best = i;
    return best;
}

static void run(FourBands& a, int ch, double hz, double amp, double fs, double seconds) {
    const int n = (int)(seconds * fs);
    std::vector<double> buf[4];
    for (auto& b : buf) b.assign(64, 0.0);
    for (int i0 = 0; i0 < n; i0 += 64) {
        for (int k = 0; k < 64; ++k) buf[ch][k] = amp * std::sin(2.0 * M_PI * hz * (i0 + k) / fs);
        const double* p[4] = {buf[0].data(), buf[1].data(), buf[2].data(), buf[3].data()};
        a.process(p, 64);
    }
}

TEST_CASE("analyser: a 1 kHz sine on W") {
    FourBands a; a.prepare(48000.0);
    run(a, 0, 1000.0, 0.5, 48000.0, 2.0);
    float lv[4][sx::kNumBands];
    a.levelsDb(lv);
    const int b = bandOf(1000.0);
    CHECK(std::fabs(lv[0][b] + 9.03) < 0.3);
    // The skirt of strx's elliptic band-pass: a sine at one band's centre
    // reads about 16 dB down in its neighbours, and far less two bands away.
    CHECK(lv[0][b - 1] < lv[0][b] - 12.0);
    CHECK(lv[0][b + 1] < lv[0][b] - 12.0);
    CHECK(lv[0][b - 2] < lv[0][b] - 30.0);
    CHECK(lv[0][b + 2] < lv[0][b] - 30.0);
    for (int c = 1; c < 4; ++c) CHECK(lv[c][b] == -200.0f);
}

TEST_CASE("analyser: channels keep their names") {
    FourBands a; a.prepare(48000.0);
    run(a, 1, 250.0, 0.5, 48000.0, 2.0);   // X
    float lv[4][sx::kNumBands];
    a.levelsDb(lv);
    const int b = bandOf(250.0);
    CHECK(lv[1][b] > -12.0f);
    CHECK(lv[0][b] == -200.0f);
    CHECK(lv[2][b] == -200.0f);
    CHECK(lv[3][b] == -200.0f);
}

TEST_CASE("analyser: count follows the sample rate") {
    FourBands a;
    a.prepare(48000.0); CHECK(a.count() == sx::measurableBands(48000.0)); CHECK(a.count() == 30);
    a.prepare(96000.0); CHECK(a.count() == 31);
}

TEST_CASE("analyser: reset forgets") {
    FourBands a; a.prepare(48000.0);
    run(a, 0, 1000.0, 0.5, 48000.0, 0.5);
    a.reset();
    float lv[4][sx::kNumBands];
    a.levelsDb(lv);
    CHECK(lv[0][bandOf(1000.0)] == -200.0f);
}
