// SEAM-LTM · seam_decoder_exchange_test — which tables may feed which block,
// and the targets the fit is given (plan 4 of the hub, spec Design 5).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_decoder_exchange.h"

#include <cmath>
#include <cstring>
#include <string>

using namespace Seam;

namespace {

// A band table as strx proposes it: flat comp_db, every band settled, the
// decoder in Normal, bypass off, multipink on four slots at -23 dB.
SeamHubBandTable table(int test = 0, int slots = 4, double levelDb = -40.0) {
    SeamHubBandTable t;
    std::memset(&t, 0, sizeof t);
    t.bandCount = 31;
    t.hasDecoder = 1;
    t.integrationSec = 600.0;
    t.sourceLevelDb = -23.0;
    t.sampleRate = 48000.0;
    t.emitterKind = kSeamHubPink;
    t.emitterSlots = slots;
    t.decoder.test = (uint32_t)test;
    t.decoder.stoneOfModel = 1;
    t.decoder.cutHz = 160.0;
    for (int i = 0; i < 31; ++i) {
        t.bands[i].hz = exchange::bandHz(i);
        t.bands[i].compDb = 0.0;
        t.bands[i].levelDb = levelDb;
        t.bands[i].settled = 1.0;
    }
    return t;
}

bool says(const char* msg, const char* word) { return msg && std::string(msg).find(word) != std::string::npos; }

} // namespace

TEST_CASE("exchange: common table accepted, and its refusals") {
    CHECK(exchange::checkCommon(table(), 0, 0, 1, 160.0) == nullptr);
    CHECK(says(exchange::checkCommon(table(1), 0, 0, 1, 160.0), "test W"));
    SeamHubBandTable b = table(); b.decoder.bypass = 1;
    CHECK(says(exchange::checkCommon(b, 0, 0, 1, 160.0), "bypass"));
    CHECK(says(exchange::checkCommon(table(0, 1), 0, 0, 1, 160.0), "decorrelated"));
    SeamHubBandTable g = table(); g.emitterKind = kSeamHubGlide;
    CHECK(says(exchange::checkCommon(g, 0, 0, 1, 160.0), "pink"));
    SeamHubBandTable n = table(); n.hasDecoder = 0;
    CHECK(says(exchange::checkCommon(n, 0, 0, 1, 160.0), "decoder"));
}

TEST_CASE("exchange: common table under another calibration is refused") {
    SeamHubBandTable t = table(); t.decoder.commonId = 7;
    CHECK(says(exchange::checkCommon(t, 0, 0, 1, 160.0), "another common"));
    CHECK(exchange::checkCommon(t, 7, 0, 1, 160.0) == nullptr);
}

TEST_CASE("exchange: common target adds the block in force") {
    sections::Set f; f.count = 1; f.s[0] = {sections::Type::Peak, 1000.0, 2.0, 3.0}; f.gainDb = -4.0;
    const exchange::Target t = exchange::commonTarget(table(), f, 48000.0, 63.0, 16000.0);
    CHECK(t.n == 31);
    // The block's shape is in the target, its gain is not: the peak's 3 dB
    // stands above the target's level-free mean.
    CHECK(std::fabs((t.db[17] - t.db[5]) - (exchange::detail::setDb(f, exchange::bandHz(17), 48000.0, false) -
                                             exchange::detail::setDb(f, exchange::bandHz(5), 48000.0, false))) < 1e-9);
    CHECK(t.w[17] == 1.0);
    CHECK(t.w[0] == 0.0);                         // 20 Hz, below fitLo
    CHECK(t.w[30] == 0.0);                        // 20 kHz, above fitHi
    SeamHubBandTable u = table(); u.bands[17].settled = 0.5;
    CHECK(exchange::commonTarget(u, sections::Set{}, 48000.0, 63.0, 16000.0).w[17] == 0.0);
    SeamHubBandTable short_ = table(); short_.bandCount = 29;
    CHECK(exchange::commonTarget(short_, sections::Set{}, 48000.0, 63.0, 16000.0).n == 29);
}

// The common block corrects shape, never level. comp_db is referred to the
// mean of 31.5 Hz-16 kHz, so bands below Fit Low that the block never lifts
// pull every band in the fit's range down by a few dB, and each COMMON took
// that much off S.T.ONE: about 3 dB a round at the meter, 2.4-3.1 dB in the
// tables (Giuseppe, 2026-11-30). The target's weighted mean is now zero, and
// the level moves only with the block's headroom gain.
TEST_CASE("exchange: common target carries no level") {
    SeamHubBandTable t = table();
    for (int i = 0; i < 31; ++i) t.bands[i].compDb = exchange::bandHz(i) < 120.0 ? 15.0 : -3.0;
    const exchange::Target g = exchange::commonTarget(t, sections::Set{}, 48000.0, 120.0, 16000.0);
    for (int i = 0; i < 31; ++i)
        if (g.w[i] > 0.0) CHECK(std::fabs(g.db[i]) < 1e-9);
    // A level already built into the sections in force comes out of them.
    sections::Set f; f.count = 1; f.s[0] = {sections::Type::LowShelf, 30000.0, 0.7, -15.0};
    const exchange::Target h = exchange::commonTarget(table(), f, 96000.0, 120.0, 16000.0);
    double sw = 0.0, swd = 0.0;
    for (int i = 0; i < 31; ++i) { sw += h.w[i]; swd += h.w[i] * h.db[i]; }
    CHECK(std::fabs(swd / sw) < 1e-9);
}

TEST_CASE("exchange: difference pair refusals") {
    const SeamHubBandTable w = table(1), d = table(0);
    CHECK(exchange::checkDifference(w, d, 1, 1, 0) == nullptr);
    SeamHubBandTable dl = d; dl.sourceLevelDb = -22.9;
    CHECK(says(exchange::checkDifference(w, dl, 1, 1, 0), "source levels"));
    CHECK(says(exchange::checkDifference(w, d, 1, 2, 0), "STONE"));
    CHECK(says(exchange::checkDifference(table(2), d, 1, 1, 0), "test W"));
    CHECK(says(exchange::checkDifference(w, table(0, 1), 1, 1, 0), "decorrelated"));
    SeamHubBandTable wb = w; wb.decoder.bypass = 1;
    CHECK(says(exchange::checkDifference(wb, d, 1, 1, 0), "bypass"));
    SeamHubBandTable db = d; db.decoder.bypass = 1;
    CHECK(says(exchange::checkDifference(w, db, 1, 1, 0), "bypass"));
    SeamHubBandTable w3 = w; w3.decoder.differenceId = 3;
    CHECK(says(exchange::checkDifference(w3, d, 1, 1, 0), "difference"));
    CHECK(says(exchange::checkDifference(w3, d, 1, 1, 3), "difference"));
    SeamHubBandTable dc = d; dc.decoder.cutHz = 180.0;
    CHECK(says(exchange::checkDifference(w, dc, 1, 1, 0), "cut"));
    SeamHubBandTable dm = d; dm.decoder.stoneOfModel = 2;
    CHECK(says(exchange::checkDifference(w, dm, 1, 1, 0), "body"));
}

// The ratio R = W / dipoles holds only when every block outside the test
// selector is the same for both tables. On 2026-11-30 a W measured under a
// common block of about -13 dB in the mids was paired with a D measured
// before it, and the fit put +15.6 dB on W to undo the common block.
TEST_CASE("exchange: difference pair under different chains is refused") {
    const SeamHubBandTable w = table(1), d = table(0);
    SeamHubBandTable wc = w; wc.decoder.commonId = 2;
    CHECK(says(exchange::checkDifference(wc, d, 1, 1, 0), "common"));
    SeamHubBandTable dc = d; dc.decoder.commonId = 2;
    CHECK(exchange::checkDifference(wc, dc, 1, 1, 0) == nullptr);
    SeamHubBandTable wp = w; wp.decoder.pieceOn = 1;
    CHECK(says(exchange::checkDifference(wp, d, 1, 1, 0), "piece"));
    SeamHubBandTable ws = w; ws.decoder.subOn = 1; ws.decoder.subHz = 50.0;
    CHECK(says(exchange::checkDifference(ws, d, 1, 1, 0), "sub"));
    SeamHubBandTable ds = d; ds.decoder.subOn = 1; ds.decoder.subHz = 80.0;
    CHECK(says(exchange::checkDifference(ws, ds, 1, 1, 0), "sub"));
    ds.decoder.subHz = 50.0;
    CHECK(exchange::checkDifference(ws, ds, 1, 1, 0) == nullptr);
}

// The measured dipole power carries the dipole high-pass; the target is W at
// the level of the dipoles before it (spec, Design 5: "where the dipole
// high-pass lets them through"). A W that already sits at that level, so
// that R = -10 log10 hp, is left alone, down into the transition band; with
// the former target 0 dB the fit cut W there, by -18 dB at 132 Hz on a pair
// of 2026-11-30.
TEST_CASE("exchange: difference target is referred to the unfiltered dipole") {
    exchange::DiffData d{};
    d.body = 1; d.cutHz = 160.0;
    for (int i = 0; i < 31; ++i) {
        const double hp = exchange::hpPower(exchange::bandHz(i), 160.0);
        d.valid[i] = hp >= exchange::kHpFloor ? 1 : 0;
        d.r0[i] = d.valid[i] ? -10.0 * std::log10(hp) : 0.0;
    }
    const exchange::Target t = exchange::differenceTarget(d, 63.0, 16000.0);
    for (int i = 0; i < 31; ++i) {
        CAPTURE(exchange::bandHz(i));
        if (t.w[i] > 0.0) CHECK(std::fabs(t.db[i]) < 1e-9);
    }
    CHECK(t.w[8] > 0.0);                       // 125 Hz, in the transition band, counts
}

TEST_CASE("exchange: difference ratio") {
    // P_W = P_dip: P_D = P_W, so R = 0 and R0 = -D_meas.
    sections::Set dm; dm.count = 1; dm.s[0] = {sections::Type::Peak, 1000.0, 2.0, 2.0};
    const exchange::DiffData a = exchange::diffData(table(1), table(0), dm, 48000.0);
    CHECK(std::fabs(a.r0[17] + 2.0) < 1e-9);
    CHECK(a.valid[17] == 1);
    CHECK(a.body == 1);
    CHECK(a.cutHz == 160.0);
    // P_W = 4 P_dip: P_D = (4 + 3) / 4 P_dip, so R = 10 log10 4.
    const double pdip = -40.0, pw = pdip + 10.0 * std::log10(4.0), pd = pdip + 10.0 * std::log10(7.0 / 4.0);
    const exchange::DiffData b = exchange::diffData(table(1, 4, pw), table(0, 4, pd), sections::Set{}, 48000.0);
    CHECK(std::fabs(b.r0[17] - 10.0 * std::log10(4.0)) < 0.01);
    // P_dip below 1 % of P_D: the band is not valid.
    const exchange::DiffData c = exchange::diffData(table(1, 4, -40.0), table(0, 4, -40.0 - 10.0 * std::log10(4.0 / 1.002)),
                                                    sections::Set{}, 48000.0);
    CHECK(c.valid[17] == 0);
}

TEST_CASE("exchange: difference weight follows the high-pass") {
    exchange::DiffData d{};
    for (int i = 0; i < 31; ++i) d.valid[i] = 1;
    d.body = 1;
    d.cutHz = exchange::bandHz(14);           // 501 Hz, on a band centre
    const exchange::Target t = exchange::differenceTarget(d, 20.0, 20000.0);
    CHECK(std::fabs(t.w[14] - 0.25) < 1e-9);
    CHECK(t.w[8] < 1e-4);                      // a quarter of the cut, two octaves down
}

TEST_CASE("exchange: stale difference follows the model") {
    exchange::DiffData d{};
    for (int i = 0; i < 31; ++i) { d.valid[i] = 1; d.r0[i] = 1.0; }
    d.body = 1; d.cutHz = 160.0;
    const exchange::DiffData m = exchange::moveDiffData(d, 1, 200.0, 48000.0);
    CHECK(m.cutHz == 200.0);
    for (int i : {10, 14, 20}) {
        const double f = exchange::bandHz(i);
        const st::Bell bo = st::bodyBell(st::Body::Stone, 160.0), bn = st::bodyBell(st::Body::Stone, 200.0);
        const double want = 1.0 + (fit::sectionDb({1, bn.f0, bn.q, bn.gainDb}, f, 48000.0) -
                                   fit::sectionDb({1, bo.f0, bo.q, bo.gainDb}, f, 48000.0)) -
                            10.0 * std::log10(exchange::hpPower(f, 200.0) / exchange::hpPower(f, 160.0));
        CHECK(std::fabs(m.r0[i] - want) < 1e-9);
        CHECK(m.valid[i] == 1);
    }
    CHECK(m.valid[0] == 0);                    // 20 Hz: hp at 160 Hz below 1e-6
}

TEST_CASE("exchange: too few bands") {
    SeamHubBandTable t = table();
    for (int i = 0; i < 31; ++i) t.bands[i].settled = (i >= 14 && i <= 16) ? 1.0 : 0.2;
    const exchange::Target tg = exchange::commonTarget(t, sections::Set{}, 48000.0, 63.0, 16000.0);
    const fit::Result r = fit::solve(tg.hz, tg.db, tg.w, tg.n, 48000.0, fit::Settings{8, 63.0, 16000.0, 200.0});
    CHECK(r.error != nullptr);
    CHECK(r.count == 0);
}

TEST_CASE("exchange: a fit result becomes a set") {
    fit::Result r; r.count = 2;
    r.s[0] = {2, 120.0, 0.7, -8.0}; r.s[1] = {3, 9000.0, 0.7, 5.0};
    const sections::Set s = exchange::toSet(r, -5.0);
    CHECK(s.count == 2);
    CHECK(s.s[0].type == sections::Type::LowShelf);
    CHECK(s.s[1].type == sections::Type::HighShelf);
    CHECK(s.s[1].hz == 9000.0);
    CHECK(s.gainDb == -5.0);
}

// Final review of plan 4: a D table is a residual of the whole chain in force,
// so the difference block, the cut and the body must be the ones in force,
// and piece/room must be off (a choice of timbre is not a correction).
TEST_CASE("exchange: common table measured under another chain is refused") {
    SeamHubBandTable d = table(); d.decoder.differenceId = 3;
    CHECK(says(exchange::checkCommon(d, 0, 0, 1, 160.0), "difference"));
    CHECK(exchange::checkCommon(d, 0, 3, 1, 160.0) == nullptr);
    CHECK(says(exchange::checkCommon(table(), 0, 0, 1, 180.0), "cut"));
    CHECK(says(exchange::checkCommon(table(), 0, 0, 2, 160.0), "body"));
    SeamHubBandTable p = table(); p.decoder.pieceOn = 1;
    CHECK(says(exchange::checkCommon(p, 0, 0, 1, 160.0), "piece"));
}

// The sub high-pass belongs to the system: a D table measured with it on is
// not a deficit for the common block to lift.
TEST_CASE("exchange: common target leaves the sub high-pass alone") {
    SeamHubBandTable t = table(); t.decoder.subOn = 1; t.decoder.subHz = exchange::bandHz(10);   // 200 Hz
    const exchange::Target g = exchange::commonTarget(t, sections::Set{}, 48000.0, 20.0, 20000.0);
    // -6 dB at the sub's cut, against 6.3 kHz where the sub high-pass is flat
    // (the target's level is its weighted mean, so only differences count).
    CHECK(std::fabs((g.db[10] - g.db[25]) -
                    (10.0 * std::log10(0.25) - 10.0 * std::log10(exchange::hpPower(exchange::bandHz(25), t.decoder.subHz)))) < 1e-9);
    CHECK(g.w[10] == 1.0);
    CHECK(g.w[4] == 0.0);                                              // 50 Hz: the sub below -20 dB
}
