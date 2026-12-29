// GRAPPOLO's measuring core: differences, absolute level, polarity, and what
// must not disturb them. Synthetic signals, 48 and 96 kHz.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "grappolo_dsp.h"

#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <vector>

using namespace Seam::grappolo;

namespace {

constexpr int kBlock = 512;
constexpr double kPi = 3.14159265358979323846;

// Pink-like: white noise through three one-poles, about -23 dBFS.
struct Noise {
    std::mt19937 rng;
    std::normal_distribution<double> white{0.0, 1.0};
    double a = 0, b = 0, c = 0;
    explicit Noise(unsigned seed) : rng(seed) {}
    double operator()() {
        const double w = white(rng);
        a = 0.997 * a + 0.030 * w;
        b = 0.960 * b + 0.080 * w;
        c = 0.600 * c + 0.150 * w;
        return 0.13 * (a + b + c + 0.05 * w);
    }
};

double db(double g) { return std::pow(10.0, g / 20.0); }

// fill(t, x): one frame of eight samples at sample index t.
using Fill = std::function<void(long, double*)>;

Snapshot run(Matcher& m, double fs, double from, double to, const Fill& fill, int channels = 8) {
    std::vector<std::vector<float>> buf(8, std::vector<float>(kBlock));
    const float* in[8] = {};
    for (int c = 0; c < channels; ++c) in[c] = buf[c].data();   // the rest stay null
    Snapshot s{};
    const long end = std::lround(to * fs);
    for (long t = std::lround(from * fs); t < end; t += kBlock) {
        const int n = (int)std::min<long>(kBlock, end - t);
        for (int i = 0; i < n; ++i) {
            double x[8] = {};
            fill(t + i, x);
            for (int c = 0; c < 8; ++c) buf[c][i] = (float)x[c];
        }
        m.process(in, channels, n);
        m.tryRead(s);
    }
    return s;
}

template <class F> void atBothRates(F f) {
    for (double fs : {48000.0, 96000.0}) {
        CAPTURE(fs);
        auto m = std::make_unique<Matcher>();
        m->prepare(fs);
        f(*m, fs);
    }
}

} // namespace

TEST_CASE("differences are found") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(1);
        const double g[4] = {0.0, 0.4, -1.2, -6.0};
        const Snapshot s = run(m, fs, 0, 15, [&](long, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v * db(g[c % 4]);
        });
        for (int c = 0; c < 8; ++c)
            CHECK(std::fabs(s.mic[c].diffDb - g[c % 4]) < 0.05);
        CHECK(std::fabs(s.seconds - 15.0) < 0.02);
        CHECK(s.sampleRate == fs);
    });
}

TEST_CASE("absolute level, already right after four seconds") {
    atBothRates([](Matcher& m, double fs) {
        const double a = db(-23.0) * std::sqrt(2.0);
        const Snapshot s = run(m, fs, 0, 4, [&](long t, double* x) {
            for (int c = 0; c < 8; ++c) x[c] = a * std::sin(2 * kPi * 1000.0 * t / fs);
        });
        CHECK(std::fabs(s.mic[0].levelDb + 23.0) < 0.05);
        CHECK(std::fabs(s.mic[7].levelDb + 23.0) < 0.05);
    });
}

TEST_CASE("an inverted channel correlates near -1") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(2);
        const Snapshot s = run(m, fs, 0, 15, [&](long, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = c == 4 ? -v : v;
        });
        for (int c = 0; c < 8; ++c) {
            CAPTURE(c);
            if (c == 4) CHECK(s.mic[c].corr < -0.99); else CHECK(s.mic[c].corr > 0.99);
        }
        CHECK(std::fabs(s.mic[4].diffDb) < 0.05);
    });
}

TEST_CASE("independent noise does not correlate") {
    atBothRates([](Matcher& m, double fs) {
        std::vector<Noise> n;
        for (unsigned c = 0; c < 8; ++c) n.emplace_back(100 + 7919 * c);
        const Snapshot s = run(m, fs, 0, 15, [&](long, double* x) {
            for (int c = 0; c < 8; ++c) x[c] = n[c]();
        });
        for (int c = 1; c < 8; ++c) CHECK(std::fabs(s.mic[c].corr) < 0.5);
    });
}

TEST_CASE("rumble does not move a difference") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(3);
        const Snapshot s = run(m, fs, 0, 15, [&](long t, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v;
            x[2] += db(-20.0) * std::sin(2 * kPi * 40.0 * t / fs);
        });
        CHECK(std::fabs(s.mic[2].diffDb) < 0.1);
        CHECK(s.mic[2].levelDb > s.mic[1].levelDb + 1.0);   // the rumble was really there
    });
}

TEST_CASE("a gain turned while reading is followed within ten seconds") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(4);
        const long turn = std::lround(15 * fs);
        const Snapshot s = run(m, fs, 0, 25, [&](long t, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v;
            if (t >= turn) x[3] *= db(1.0);
        });
        CHECK(std::fabs(s.mic[3].diffDb - 1.0) < 0.05);
    });
}

TEST_CASE("a driver glitch does not stick") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(5);
        const long g = std::lround(5 * fs);
        const Snapshot s = run(m, fs, 0, 20, [&](long t, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v;
            if (t == g)     x[1] = std::numeric_limits<double>::quiet_NaN();
            if (t == g + 1) x[1] = std::numeric_limits<double>::infinity();
            if (t == g + 2) x[1] = 1e30;
        });
        for (int c = 0; c < 8; ++c) {
            CAPTURE(c);
            CHECK(std::isfinite(s.mic[c].levelDb));
            CHECK(std::isfinite(s.mic[c].corr));
            CHECK(std::fabs(s.mic[c].diffDb) < 0.2);
        }
    });
}

TEST_CASE("silence and clipping are told") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(6);
        auto fill = [&](long t, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v;
            x[5] = 0.0;
            if (t == std::lround(11 * fs)) x[6] = 1.0;
        };
        Snapshot s = run(m, fs, 0, 12, fill);
        CHECK(s.mic[5].silent);
        CHECK_FALSE(s.mic[0].silent);
        CHECK(s.mic[6].clipped);
        CHECK_FALSE(s.mic[0].clipped);
        s = run(m, fs, 12, 14.5, fill);
        CHECK_FALSE(s.mic[6].clipped);
    });
}

TEST_CASE("four channels: the others are absent and never read") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(7);
        const Snapshot s = run(m, fs, 0, 1, [&](long, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v;
        }, 4);
        for (int c = 0; c < 8; ++c) CHECK(s.mic[c].present == (c < 4));
    });
}

TEST_CASE("reset starts the count again") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(8);
        auto fill = [&](long, double* x) { const double v = n(); for (int c = 0; c < 8; ++c) x[c] = v; };
        run(m, fs, 0, 2, fill);
        m.requestReset();
        const Snapshot s = run(m, fs, 2, 2 + 0.9 * kBlock / fs, fill);
        CHECK(s.seconds > 0.0);
        CHECK(s.seconds <= kBlock / fs);
    });
}

TEST_CASE_TEMPLATE("the audio passes bit for bit", S, float, double) {
    std::vector<S> a(64), b(64), out0(64), out1(64);
    std::mt19937 rng(9);
    for (int i = 0; i < 64; ++i) { a[i] = (S)rng() / (S)7; b[i] = -(S)rng(); }
    a[3] = std::numeric_limits<S>::quiet_NaN();
    a[4] = std::numeric_limits<S>::infinity();
    const std::vector<S> keep = a;
    const S* in[2] = {a.data(), b.data()};
    S* out[2] = {out0.data(), out1.data()};
    passThrough(in, out, 2, 64);
    CHECK(std::memcmp(out0.data(), a.data(), 64 * sizeof(S)) == 0);
    CHECK(std::memcmp(out1.data(), b.data(), 64 * sizeof(S)) == 0);
    S* same[2] = {a.data(), b.data()};
    passThrough(in, same, 2, 64);
    CHECK(std::memcmp(a.data(), keep.data(), 64 * sizeof(S)) == 0);
}

TEST_CASE("a channel without a buffer, as some hosts hand a silent one") {
    std::vector<float> a(64, 0.5f), out0(64, 9.f), out1(64, 9.f);
    const float* in[3] = {a.data(), nullptr, a.data()};
    float* out[3] = {out0.data(), out1.data(), nullptr};
    passThrough(in, out, 3, 64);
    CHECK(out0[63] == 0.5f);
    CHECK(out1[0] == 0.f);
    CHECK(out1[63] == 0.f);

    auto m = std::make_unique<Matcher>();
    m->prepare(48000.0);
    m->process(in, 3, 64);
    Snapshot s;
    REQUIRE(m->tryRead(s));
    CHECK(s.mic[1].present);
    CHECK(s.mic[1].silent);
    CHECK_FALSE(s.mic[2].silent);
}

TEST_CASE("after a bump nothing counts until the reading is clean") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(10);
        auto fill = [&](long t, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v;
            if (t >= std::lround(12 * fs) && t < std::lround(12.3 * fs)) x[0] = t % 2 ? 1.0 : -1.0;
        };
        run(m, fs, 0, 12.3, fill);
        // Every tenth of a second: either it says clipped, or it is not
        // settled, or it is right.
        for (int k = 123; k < 300; ++k) {
            const Snapshot s = run(m, fs, k * 0.1, (k + 1) * 0.1, fill);
            const bool counts = !s.mic[0].clipped && s.seconds >= kSettleSec;
            if (counts) CHECK(std::fabs(s.mic[1].diffDb) < 0.1);
            if (k == 299) CHECK(counts);
        }
    });
}

TEST_CASE("above 2 kHz the difference does not listen") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(11);
        const Snapshot s = run(m, fs, 0, 12, [&](long t, double* x) {
            const double v = n();
            for (int c = 0; c < 8; ++c) x[c] = v;
            x[2] += db(-25.0) * std::sin(2 * kPi * 8000.0 * t / fs);
        });
        CHECK(std::fabs(s.mic[2].diffDb) < 0.1);
    });
}

TEST_CASE("above 800 Hz the polarity does not listen") {
    atBothRates([](Matcher& m, double fs) {
        Noise n(12);
        const Snapshot s = run(m, fs, 0, 12, [&](long t, double* x) {
            const double v = n(), high = db(-20.0) * std::sin(2 * kPi * 3000.0 * t / fs);
            for (int c = 0; c < 8; ++c) x[c] = v + high;
            x[3] = v - high;   // a few centimetres turn the sign up there
        });
        CHECK(s.mic[3].corr > 0.95);
    });
}
