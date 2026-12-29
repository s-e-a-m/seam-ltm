// GRAPPOLO's verdicts: the target from the hub or by hand, the lights, the
// polarity, and the words.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "grappolo_view.h"

#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace Seam::grappolo;

namespace {

SeamHubMember pink(double db, bool active, uint32_t instance = 1) {
    SeamHubMember m;
    std::memset(&m, 0, sizeof m);
    std::snprintf(m.name, sizeof m.name, "multipink");
    m.instance = instance;
    m.hasState = 1;
    m.state.kind = kSeamHubPink;
    m.state.active = active ? 1u : 0u;
    m.state.levelDb = db;
    return m;
}

// Eight microphones, all equal and in phase, settled, microphone 1 at -23.
Snapshot equal(double seconds = 20.0) {
    Snapshot s;
    s.seconds = seconds;
    s.sampleRate = 48000.0;
    for (auto& m : s.mic) {
        m.levelDb = -23.0; m.diffDb = 0.0; m.corr = 1.0;
        m.present = true; m.silent = false; m.clipped = false;
    }
    return s;
}

} // namespace

TEST_CASE("one multipink sounding gives the target") {
    const SeamHubMember m = pink(-23.0, true);
    const Target t = resolveTarget(true, -18.0, &m, 1);
    CHECK(t.db == doctest::Approx(-23.0));
    CHECK(t.origin == Origin::Hub);
    CHECK(t.text == "multipink#1");
}

TEST_CASE("nothing sounding: the number set by hand, and it says so") {
    Target t = resolveTarget(true, -18.0, nullptr, 0);
    CHECK(t.db == doctest::Approx(-18.0));
    CHECK(t.origin == Origin::ManualNoEmitter);
    CHECK(t.text == "manual: no multipink sounding");

    // multipink switched off halfway
    SeamHubMember m = pink(-23.0, true);
    CHECK(resolveTarget(true, -18.0, &m, 1).origin == Origin::Hub);
    m.state.active = 0;
    t = resolveTarget(true, -18.0, &m, 1);
    CHECK(t.origin == Origin::ManualNoEmitter);
    CHECK(t.db == doctest::Approx(-18.0));
}

TEST_CASE("other members are not a target") {
    SeamHubMember g = pink(-12.0, true);
    g.state.kind = kSeamHubGlide;
    CHECK(resolveTarget(true, -23.0, &g, 1).origin == Origin::ManualNoEmitter);
    SeamHubMember early = pink(-12.0, true);
    early.hasState = 0;
    CHECK(resolveTarget(true, -23.0, &early, 1).origin == Origin::ManualNoEmitter);
}

TEST_CASE("several multipinks: agreeing they give the target, otherwise not") {
    std::vector<SeamHubMember> m = {pink(-23.0, true, 1), pink(-23.0, true, 2)};
    CHECK(resolveTarget(true, -18.0, m.data(), 2).origin == Origin::Hub);
    m[1].state.levelDb = -20.0;
    const Target t = resolveTarget(true, -18.0, m.data(), 2);
    CHECK(t.origin == Origin::ManualDisagree);
    CHECK(t.db == doctest::Approx(-18.0));
    CHECK(t.text == "manual: multipinks disagree");
    m[1].state.active = 0;   // a silent one has no say
    CHECK(resolveTarget(true, -18.0, m.data(), 2).origin == Origin::Hub);
}

TEST_CASE("manual chosen wins over the hub") {
    const SeamHubMember m = pink(-23.0, true);
    const Target t = resolveTarget(false, -18.0, &m, 1);
    CHECK(t.origin == Origin::ManualChosen);
    CHECK(t.db == doctest::Approx(-18.0));
    CHECK(t.text == "manual");
}

TEST_CASE("microphone 1 against the target, within half a decibel") {
    Snapshot s = equal();
    auto light = [&](double level) { s.mic[0].levelDb = level; return makeBoard(s, 8, -23.0).cell[0].light; };
    CHECK(light(-22.6) == Light::Good);
    CHECK(light(-23.4) == Light::Good);
    CHECK(light(-22.4) == Light::Down);
    CHECK(light(-23.6) == Light::Up);
    s.mic[0].levelDb = -23.06;
    CHECK(makeBoard(s, 8, -23.0).cell[0].number == "-23.1");
}

TEST_CASE("the others against microphone 1, within two tenths") {
    Snapshot s = equal();
    auto light = [&](double diff) { s.mic[1].diffDb = diff; return makeBoard(s, 8, -23.0).cell[1].light; };
    CHECK(light(0.2) == Light::Good);
    CHECK(light(-0.2) == Light::Good);
    CHECK(light(0.3) == Light::Down);
    CHECK(light(-0.3) == Light::Up);
    // The light judges the number that is shown: +0.2 is green, whatever is
    // behind it.
    CHECK(light(0.24) == Light::Good);
    CHECK(light(0.26) == Light::Down);
    s.mic[1].diffDb = 0.4;   CHECK(makeBoard(s, 8, -23.0).cell[1].number == "+0.4");
    s.mic[1].diffDb = -0.02; CHECK(makeBoard(s, 8, -23.0).cell[1].number == "0.0");
    // The others do not care where microphone 1 stands.
    s.mic[0].levelDb = -40.0;
    CHECK(makeBoard(s, 8, -23.0).cell[1].light == Light::Good);
}

TEST_CASE("before ten seconds nothing is judged, but the numbers show") {
    const Board b = makeBoard(equal(5.0), 8, -23.0);
    for (int c = 0; c < 8; ++c) CHECK(b.cell[c].light == Light::Wait);
    CHECK(b.cell[0].number == "-23.0");
    CHECK(makeBoard(equal(5.0), 8, -23.0).cell[1].polarity == Polarity::Unknown);
}

TEST_CASE("polarity: one of the others, microphone 1, or not clear") {
    Snapshot s = equal();
    s.mic[5].corr = -0.98;
    Board b = makeBoard(s, 8, -23.0);
    for (int c = 0; c < 8; ++c)
        CHECK(b.cell[c].polarity == (c == 5 ? Polarity::Inverted : Polarity::Same));
    CHECK(b.cell[5].note == "INVERTED");

    for (int c = 1; c < 8; ++c) s.mic[c].corr = -0.98;
    b = makeBoard(s, 8, -23.0);
    for (int c = 0; c < 8; ++c)
        CHECK(b.cell[c].polarity == (c == 0 ? Polarity::Inverted : Polarity::Same));

    s.mic[4].corr = 0.98;   // 1 and 5 inverted, the other six not
    b = makeBoard(s, 8, -23.0);
    for (int c = 0; c < 8; ++c)
        CHECK(b.cell[c].polarity == (c == 0 || c == 4 ? Polarity::Inverted : Polarity::Same));

    s = equal();
    s.mic[2].corr = -0.4;
    CHECK(makeBoard(s, 8, -23.0).cell[2].polarity == Polarity::Unknown);
    for (int c = 1; c < 8; ++c) s.mic[c].corr = 0.1;
    CHECK(makeBoard(s, 8, -23.0).cell[0].polarity == Polarity::Unknown);
}

TEST_CASE("four microphones: the other channels have no say") {
    Snapshot s = equal();
    for (int c = 4; c < 8; ++c) s.mic[c].corr = -1.0;
    const Board b = makeBoard(s, 4, -23.0);
    CHECK(b.count == 4);
    CHECK(b.cell[0].polarity == Polarity::Same);
}

TEST_CASE("eight microphones asked on four channels") {
    Snapshot s = equal();
    for (int c = 4; c < 8; ++c) s.mic[c] = MicReading{};
    const Board b = makeBoard(s, 8, -23.0);
    CHECK(b.count == 8);
    CHECK(b.cell[3].light == Light::Good);
    for (int c = 4; c < 8; ++c) {
        CHECK(b.cell[c].note == "no channel");
        CHECK(b.cell[c].number.empty());
        CHECK(b.cell[c].light == Light::Off);
        CHECK(b.cell[c].polarity == Polarity::Unknown);
    }
}

TEST_CASE("no signal and clipping say so instead of a number") {
    Snapshot s = equal();
    s.mic[2].silent = true;
    s.mic[3].clipped = true;
    Board b = makeBoard(s, 8, -23.0);
    CHECK(b.cell[2].note == "no signal"); CHECK(b.cell[2].number.empty()); CHECK(b.cell[2].light == Light::Off);
    CHECK(b.cell[3].note == "CLIP");      CHECK(b.cell[3].number.empty()); CHECK(b.cell[3].light == Light::Off);
    CHECK(b.cell[4].light == Light::Good);

    s = equal();
    s.mic[0].silent = true;   // no reference, no differences
    b = makeBoard(s, 8, -23.0);
    for (int c = 0; c < 8; ++c) CHECK(b.cell[c].light == Light::Off);
    CHECK(b.cell[1].number.empty());
    CHECK(b.cell[1].note == "no ref");
}

TEST_CASE("what 0 dBFS stands for, only with microphone 1 at the target") {
    Snapshot s = equal();
    auto text = [&](double spl) { return fullScaleText(makeBoard(s, 8, -23.0), -23.0, spl); };
    CHECK(text(90.0) == "0 dBFS = 113 dB(C)");
    CHECK(text(90.4) == "0 dBFS = 113.4 dB(C)");
    CHECK(text(0.0).empty());
    s.mic[0].levelDb = -30.0;
    CHECK(text(90.0) == "0 dBFS: mic 1 not at target");
    CHECK(text(0.0).empty());
    s.mic[0].silent = true;
    CHECK(text(90.0) == "0 dBFS: mic 1 not at target");
    s = equal(5.0);
    CHECK(text(90.0).empty());
}

TEST_CASE("an even split of the polarities names nobody") {
    // Two microphones: which of the two is wrong cannot be known.
    Snapshot s = equal();
    for (int c = 2; c < 8; ++c) s.mic[c].silent = true;
    s.mic[1].corr = -0.98;
    Board b = makeBoard(s, 4, -23.0);
    CHECK(b.cell[0].polarity == Polarity::Unknown);
    CHECK(b.cell[0].note.empty());
    CHECK(b.cell[1].polarity == Polarity::Opposed);
    CHECK(b.cell[1].note == "OPPOSED");

    // Two against two.
    s = equal();
    s.mic[2].corr = s.mic[3].corr = -0.98;
    b = makeBoard(s, 4, -23.0);
    CHECK(b.cell[0].polarity == Polarity::Unknown);
    CHECK(b.cell[1].polarity == Polarity::Unknown);
    CHECK(b.cell[2].polarity == Polarity::Opposed);
    CHECK(b.cell[3].polarity == Polarity::Opposed);

    // Three against one: it is microphone 1.
    s.mic[1].corr = -0.98;
    b = makeBoard(s, 4, -23.0);
    CHECK(b.cell[0].polarity == Polarity::Inverted);
    CHECK(b.cell[1].polarity == Polarity::Same);
}

TEST_CASE("a reading older than a second is no reading") {
    CHECK(whileHeard(equal(), 0.5).seconds == 20.0);
    const Snapshot old = whileHeard(equal(), 1.5);
    CHECK(old.seconds == 0.0);
    CHECK_FALSE(old.mic[0].present);
    CHECK(progressText(old.seconds) == "waiting for audio");
}

TEST_CASE("the hub library missing is not the same as no multipink") {
    const Target t = resolveTarget(true, -18.0, nullptr, -1);
    CHECK(t.origin == Origin::ManualNoHub);
    CHECK(t.db == doctest::Approx(-18.0));
    CHECK(t.text == "manual: no hub");
}

TEST_CASE("before any audio nothing is said about the channels") {
    const Board b = makeBoard(Snapshot{}, 4, -23.0);
    for (int c = 0; c < 4; ++c) {
        CHECK(b.cell[c].note.empty());
        CHECK(b.cell[c].light == Light::Off);
    }
    CHECK(progressText(0.0) == "waiting for audio");
    CHECK(progressText(6.4) == "reading 6 of 10 s");
    CHECK(progressText(10.0).empty());
}
