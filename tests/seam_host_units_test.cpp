// seam-host — the SDK-free parts: test signals, the float WAV writer, the
// scenario parser.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "scenario.h"
#include "signals.h"
#include "wav.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace seamhost;

namespace {
std::vector<float> render(const SignalSpec& spec, int frames, double rate = 48000.0) {
    Signal s(spec, rate);
    std::vector<float> v(static_cast<size_t>(frames));
    s.render(v.data(), frames);
    return v;
}

double energy(const std::vector<float>& v) {
    double e = 0;
    for (float x : v)
        e += double(x) * x;
    return e;
}

// One-pole split at roughly `hz`: low part and high part of `v`.
void split(const std::vector<float>& v, double hz, std::vector<float>& lo, std::vector<float>& hi) {
    const double a = std::exp(-2.0 * M_PI * hz / 48000.0);
    double y = 0;
    lo.clear();
    hi.clear();
    for (float x : v) {
        y = (1 - a) * x + a * y;
        lo.push_back(float(y));
        hi.push_back(float(x - y));
    }
}
} // namespace

// ─── signals ───────────────────────────────────────────────────────────────

TEST_CASE("sine at -6 dBFS peaks at 0.5012 within 1e-4") {
    SignalSpec spec;
    spec.kind = SignalSpec::Sine;
    spec.hz = 1000;
    spec.dbfs = -6;
    float p = 0;
    for (float x : render(spec, 4800))
        p = std::max(p, std::fabs(x));
    CHECK(std::fabs(p - 0.501187f) < 1e-4);
}

TEST_CASE("impulse is one sample then zeros") {
    SignalSpec spec;
    spec.kind = SignalSpec::Impulse;
    spec.dbfs = 0;
    auto v = render(spec, 100);
    CHECK(v[0] == doctest::Approx(1.0));
    for (size_t k = 1; k < v.size(); ++k)
        CHECK(v[k] == 0.0f);
}

TEST_CASE("an impulse is one sample even across render calls") {
    SignalSpec spec;
    spec.kind = SignalSpec::Impulse;
    Signal s(spec, 48000.0);
    std::vector<float> a(10), b(10);
    s.render(a.data(), 10);
    s.render(b.data(), 10);
    CHECK(a[0] != 0.0f);
    for (float x : b)
        CHECK(x == 0.0f);
}

TEST_CASE("white with the same seed repeats, with another seed differs") {
    SignalSpec a;
    a.kind = SignalSpec::White;
    a.seed = 7;
    SignalSpec b = a;
    SignalSpec c = a;
    c.seed = 8;
    CHECK(render(a, 1000) == render(b, 1000));
    CHECK(render(a, 1000) != render(c, 1000));
}

TEST_CASE("pink has more energy below 1 kHz than above 4 kHz") {
    SignalSpec spec;
    spec.kind = SignalSpec::Pink;
    auto v = render(spec, 96000);
    std::vector<float> lo, rest, mid, hi;
    split(v, 1000, lo, rest);
    split(rest, 4000, mid, hi);
    CHECK(energy(lo) > 2.0 * energy(hi));

    SignalSpec w;
    w.kind = SignalSpec::White;
    auto wv = render(w, 96000);
    split(wv, 1000, lo, rest);
    split(rest, 4000, mid, hi);
    CHECK(energy(hi) > energy(lo)); // white, for contrast: the test can tell
}

TEST_CASE("silence is zeros") {
    SignalSpec spec;
    spec.kind = SignalSpec::Silence;
    for (float x : render(spec, 512))
        CHECK(x == 0.0f);
}

// ─── wav ───────────────────────────────────────────────────────────────────

TEST_CASE("wav header says float, rate and channel count; data round-trips") {
    std::vector<std::vector<float>> ch(2, std::vector<float>(100));
    for (int k = 0; k < 100; ++k) {
        ch[0][k] = k * 0.01f;
        ch[1][k] = -k * 0.01f;
    }
    const std::string path = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") +
                             "/seam_host_units_test.wav";
    std::string error;
    REQUIRE_MESSAGE(writeWav(path, ch, 48000.0, error), error);
    std::ifstream f(path, std::ios::binary);
    std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), {});
    std::remove(path.c_str());
    REQUIRE(b.size() >= 44 + 800);
    auto u16 = [&](size_t o) { return unsigned(b[o] | b[o + 1] << 8); };
    auto u32 = [&](size_t o) { return uint32_t(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | uint32_t(b[o + 3]) << 24); };
    CHECK(std::memcmp(&b[0], "RIFF", 4) == 0);
    CHECK(std::memcmp(&b[8], "WAVE", 4) == 0);
    CHECK(std::memcmp(&b[12], "fmt ", 4) == 0);
    CHECK(u16(20) == 3);
    CHECK(u16(22) == 2);
    CHECK(u32(24) == 48000);
    CHECK(u16(34) == 32);
    size_t o = 12;
    while (o + 8 <= b.size() && std::memcmp(&b[o], "data", 4) != 0)
        o += 8 + u32(o + 4);
    REQUIRE(o + 8 <= b.size());
    CHECK(u32(o + 4) == 800);
    float s[200];
    std::memcpy(s, &b[o + 8], 800);
    for (int k = 0; k < 100; ++k) {
        CHECK(s[2 * k] == ch[0][k]);
        CHECK(s[2 * k + 1] == ch[1][k]);
    }
}

// ─── scenario ──────────────────────────────────────────────────────────────

TEST_CASE("a full scenario parses") {
    const char* text = R"(scenario full
signal sine 1000 -12 seed 3
length 4
rates 44100 48000 96000
blocks 512 64 1
when generator
at 0.5 transport stop
at 0.6 transport play
at 1.0 bus out * off
at 1.5 bus out * on
at 2.0 param * 1.0
at 2.5 param 12 default
at 3.0 active off
at 3.1 active on
expect finite
expect fresh-return
)";
    std::string error;
    auto s = parseScenario(text, "full.scn", error);
    REQUIRE_MESSAGE(s.has_value(), error);
    CHECK(s->name == "full");
    CHECK(s->signal.kind == SignalSpec::Sine);
    CHECK(s->signal.hz == 1000);
    CHECK(s->signal.dbfs == -12);
    CHECK(s->signal.seed == 3);
    CHECK(s->length == 4);
    CHECK(s->rates == std::vector<double>{44100, 48000, 96000});
    CHECK(s->blocks == std::vector<int>{512, 64, 1});
    CHECK(s->when == std::vector<std::string>{"generator"});
    REQUIRE(s->gestures.size() == 8);
    CHECK(s->gestures[2].t == 1.0);
    CHECK(s->gestures[2].what == "bus");
    CHECK(s->gestures[2].args == std::vector<std::string>{"out", "*", "off"});
    CHECK(s->gestures[2].line == 9);
    CHECK(s->expects == std::vector<std::string>{"finite", "fresh-return"});
}

TEST_CASE("unknown statement is an error with file:line") {
    std::string error;
    auto s = parseScenario("scenario x\nlength 2\nfrobnicate 3\n", "x.scn", error);
    CHECK_FALSE(s.has_value());
    CHECK(error.find("x.scn:3:") == 0);
}

TEST_CASE("unknown gesture and unknown expect are errors") {
    std::string error;
    CHECK_FALSE(parseScenario("scenario x\nat 1 wiggle on\n", "x.scn", error).has_value());
    CHECK(error.find("x.scn:2:") == 0);
    CHECK_FALSE(parseScenario("scenario x\nexpect miracles\n", "x.scn", error).has_value());
    CHECK(error.find("x.scn:2:") == 0);
}

TEST_CASE("scenario must come first") {
    std::string error;
    CHECK_FALSE(parseScenario("length 2\nscenario x\n", "x.scn", error).has_value());
    CHECK(error.find("x.scn:1:") == 0);
}

TEST_CASE("gestures must be in time order") {
    std::string error;
    CHECK_FALSE(parseScenario("scenario x\nat 2 active off\nat 1 active on\n", "x.scn", error).has_value());
    CHECK(error.find("x.scn:3:") == 0);
}

TEST_CASE("time beyond length is an error") {
    std::string error;
    CHECK_FALSE(parseScenario("scenario x\nlength 2\nat 2.5 active off\n", "x.scn", error).has_value());
    CHECK(error.find("x.scn:3:") == 0);
}

TEST_CASE("comments and blank lines are ignored") {
    std::string error;
    auto s = parseScenario("# header\n\nscenario x   # trailing\n\n  # indented\nlength 1\n", "x.scn", error);
    REQUIRE_MESSAGE(s.has_value(), error);
    CHECK(s->name == "x");
    CHECK(s->length == 1);
}

TEST_CASE("param * walk parses with its four arguments") {
    std::string error;
    auto s = parseScenario("scenario x\nat 0.5 param * walk 0 1 2.0\n", "x.scn", error);
    REQUIRE_MESSAGE(s.has_value(), error);
    REQUIRE(s->gestures.size() == 1);
    CHECK(s->gestures[0].what == "param");
    CHECK(s->gestures[0].args == std::vector<std::string>{"*", "walk", "0", "1", "2.0"});
}

TEST_CASE("malformed arguments are errors") {
    std::string error;
    CHECK_FALSE(parseScenario("scenario x\nsignal sine loud -12\n", "x.scn", error).has_value());
    CHECK_FALSE(parseScenario("scenario x\nat 1 bus sideways 0 off\n", "x.scn", error).has_value());
    CHECK_FALSE(parseScenario("scenario x\nat 1 param 3 walk 0 1\n", "x.scn", error).has_value());
    CHECK_FALSE(parseScenario("scenario x\nat 1 active maybe\n", "x.scn", error).has_value());
    CHECK_FALSE(parseScenario("scenario x\nblocks 0\n", "x.scn", error).has_value());
}
