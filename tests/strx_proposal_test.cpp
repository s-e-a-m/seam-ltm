// SEAM-LTM · strx_proposal_test — the band table strx proposes on the hub
// (plan 4): its numbers, the source level read from the pink state, and the
// decoder state seen when it was saved.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "strx_proposal.h"

#include <cstring>
#include <string>

using namespace Seam::strx;

TEST_CASE("strx: band table payload") {
    AnalysisFrame fr;
    fr.bandCount = 31;
    fr.bandSeconds = 646.6f;
    for (int i = 0; i < kNumBands; ++i) {
        fr.bandComp[i] = (float)i * 0.5f;
        fr.bandLevel[i] = -40.0f - (float)i;
        fr.bandSettle[i] = i < 2 ? 0.5f : 1.0f;
    }
    SeamHubState pink{};
    pink.kind = kSeamHubPink; pink.stoneId = 1; pink.active = 1; pink.levelDb = -23.0;
    pink.u.pink.slotStart = 0; pink.u.pink.slotCount = 4;
    SeamHubMember dec{};
    dec.hasState = 1;
    dec.state.kind = kSeamHubDecoder; dec.state.stoneId = 1; dec.state.active = 1;
    dec.state.u.decoder.test = 1; dec.state.u.decoder.cutHz = 160.0; dec.state.u.decoder.commonId = 5;

    const SeamHubBandTable t = makeBandTable(fr, 96000.0, "multipink - STONE 1 - slot 0-3 - -23.0 dB", &pink, &dec);
    CHECK(t.bandCount == 31);
    CHECK(t.integrationSec == doctest::Approx(646.6).epsilon(1e-6));
    CHECK(t.sampleRate == 96000.0);
    CHECK(t.sourceLevelDb == -23.0);
    CHECK(t.emitterKind == (uint32_t)kSeamHubPink);
    CHECK(t.emitterSlots == 4);
    CHECK(std::string(t.source) == "multipink - STONE 1 - slot 0-3 - -23.0 dB");
    CHECK(t.hasDecoder == 1);
    CHECK(t.decoder.test == 1);
    CHECK(t.decoder.commonId == 5);
    CHECK(t.bands[17].hz == doctest::Approx(1000.0));
    CHECK(t.bands[17].compDb == doctest::Approx(8.5));
    CHECK(t.bands[17].levelDb == doctest::Approx(-57.0));
    CHECK(t.bands[0].settled == doctest::Approx(0.5));

    const SeamHubBandTable u = makeBandTable(fr, 48000.0, "nothing", nullptr, nullptr);
    CHECK(u.hasDecoder == 0);
    CHECK(u.emitterKind == 0);
    CHECK(u.emitterSlots == 0);
}
