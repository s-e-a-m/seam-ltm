// SEAM-LTM · seam_decoder_receiver_test — the decoder's side of the first
// exchange (plan 4 of the hub): the pending tables, the gestures, and the
// sections it says, against a fake hub.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_decoder_receiver.h"

#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace Seam;

namespace {

struct FakePort : receiver::HubPort {
    bool up = true;
    std::vector<SeamHubProposal> store;
    std::map<uint64_t, int32_t> life;
    struct T { uint64_t id; int32_t to; bool op; std::string detail; };
    std::vector<T> transitions;
    std::vector<SeamHubProposal> posted;
    uint64_t next = 100;

    bool available() const override { return up; }
    int32_t proposals(uint64_t afterId, SeamHubProposal* out, int32_t max) override {
        int32_t n = 0;
        for (const auto& p : store) if (p.id > afterId && n < max) out[n++] = p;
        return n;
    }
    int32_t lifecycle(uint64_t id) override { auto it = life.find(id); return it == life.end() ? kSeamHubNone : it->second; }
    int32_t transition(uint64_t id, int32_t to, bool byOperator, const char* detail) override {
        transitions.push_back({id, to, byOperator, detail ? detail : ""});
        life[id] = to;
        return SEAM_HUB_OK;
    }
    uint64_t post(SeamHubProposal& p) override { p.id = next++; posted.push_back(p); return p.id; }

    // A heard band table: flat, settled, through BASTONE in `test`.
    uint64_t table(uint64_t id, int test, int slots = 4, double levelDb = -40.0, uint32_t stone = 1) {
        SeamHubProposal p;
        std::memset(&p, 0, sizeof p);
        p.id = id; p.type = kSeamHubBandTable; p.stoneId = stone; p.postedUnixMs = 1764340000000ll + (int64_t)id;
        SeamHubBandTable& t = p.u.table;
        t.bandCount = 31; t.hasDecoder = 1; t.integrationSec = 646.0; t.sourceLevelDb = -23.0;
        t.sampleRate = 48000.0; t.emitterKind = kSeamHubPink; t.emitterSlots = slots;
        t.decoder.test = (uint32_t)test; t.decoder.stoneOfModel = 1; t.decoder.cutHz = 160.0;
        for (int i = 0; i < 31; ++i) {
            t.bands[i] = {exchange::bandHz(i), 0.0, levelDb, 1.0};
            // a dip around 1 kHz for the common fit to find
            if (i >= 16 && i <= 18) t.bands[i].compDb = -4.0;
        }
        store.push_back(p);
        life[id] = kSeamHubArrived;
        return id;
    }
    void evict(uint64_t id) {
        for (auto it = store.begin(); it != store.end(); ++it) if (it->id == id) { store.erase(it); break; }
    }
};

receiver::Context context() {
    receiver::Context c;
    c.stoneId = 1; c.body = 1; c.cutHz = 160.0; c.fs = 48000.0;
    c.fitLo = 63.0; c.fitHi = 16000.0; c.room = 200.0;
    return c;
}

bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }

} // namespace

TEST_CASE("receiver: pending shows three newest and marks them shown") {
    FakePort hub; receiver::Receiver r(hub);
    for (uint64_t id = 1; id <= 4; ++id) hub.table(id, 0);
    hub.life[2] = kSeamHubIgnored;
    receiver::Row rows[3];
    const int n = r.pending(rows);
    REQUIRE(n == 3);
    CHECK(rows[0].id == 4); CHECK(rows[1].id == 3); CHECK(rows[2].id == 1);
    CHECK(hub.life[4] == kSeamHubShown);
    CHECK(hub.transitions.size() == 3);
    CHECK_FALSE(hub.transitions[0].op);
    r.pending(rows);
    CHECK(hub.transitions.size() == 3);          // shown once
    CHECK(receiver::rowText(rows[0]).rfind("#4 \xC2\xB7 D \xC2\xB7 ", 0) == 0);
    CHECK(has(receiver::rowText(rows[0]), "646 s"));
}

// Only the tables a gesture can use are listed: D (Normal with decorrelated
// pink on four slots) and W. X, Y, Z and a Normal from one slot stay in the
// sheet and on disk, `arrived`, and never push a D out of the three rows
// (Giuseppe, 2026-11-30: a Y table had hidden the D under W, X and Y).
TEST_CASE("receiver: pending lists only D and W tables") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(1, 0);           // D
    hub.table(2, 1);           // W
    hub.table(3, 2);           // X
    hub.table(4, 3);           // Y
    hub.table(5, 4);           // Z
    hub.table(6, 0, 1);        // Normal, one slot: not a D
    receiver::Row rows[3];
    const int n = r.pending(rows);
    REQUIRE(n == 2);
    CHECK(rows[0].id == 2); CHECK(rows[1].id == 1);
    for (uint64_t id = 3; id <= 6; ++id) CHECK(hub.life[id] == kSeamHubArrived);
}

TEST_CASE("receiver: apply common fits, posts sections, transitions applied with detail block common") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(7, 0);
    const receiver::Outcome o = r.applyCommon(7, context());
    CHECK(o.changed);
    CHECK(o.block == kSeamHubBlockCommon);
    CHECK(o.set.count >= 1);
    CHECK(o.set.gainDb <= 0.0);
    REQUIRE(hub.posted.size() == 1);
    const SeamHubSections& s = hub.posted[0].u.sections;
    CHECK(hub.posted[0].type == (uint32_t)kSeamHubSections);
    CHECK(s.block == (uint32_t)kSeamHubBlockCommon);
    CHECK(s.count == (uint32_t)o.set.count);
    CHECK(s.offsetDb == o.set.gainDb);
    CHECK(s.fitLoHz == 63.0); CHECK(s.fitHiHz == 16000.0); CHECK(s.roomLimitHz == 200.0);
    CHECK(s.fromIds[0] == 7);
    CHECK(o.sectionsId == hub.posted[0].id);
    CHECK(hub.life[7] == kSeamHubApplied);
    CHECK(hub.transitions.back().op);
    CHECK(hub.transitions.back().detail == "block common");
}

TEST_CASE("receiver: a refused common table changes nothing") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(7, 1);                               // test W
    const receiver::Outcome o = r.applyCommon(7, context());
    CHECK_FALSE(o.changed);
    CHECK(has(o.message, "#7"));
    CHECK(has(o.message, "test W"));
    CHECK(hub.posted.empty());
}

TEST_CASE("receiver: ignore transitions by the operator") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(5, 0);
    const receiver::Outcome o = r.ignore(5);
    CHECK_FALSE(o.changed);
    CHECK(hub.life[5] == kSeamHubIgnored);
    CHECK(hub.transitions.back().op);
}

TEST_CASE("receiver: difference needs a partner and a second click") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(3, 1);                               // W only
    receiver::Row rows[3]; r.pending(rows);
    receiver::Outcome o = r.armDifference(3, context());
    CHECK_FALSE(o.changed);
    CHECK(has(o.message, "no D table"));
    hub.table(4, 0);                               // its D
    r.pending(rows);
    o = r.armDifference(3, context());
    CHECK_FALSE(o.changed);
    CHECK(has(o.message, "same position"));
    CHECK(r.armed(3)); CHECK(r.armed(4));
    CHECK(hub.posted.empty());
    o = r.confirmDifference(context());
    CHECK(o.changed);
    CHECK(o.block == kSeamHubBlockDifference);
    CHECK(o.hasDiff);
    CHECK(o.diff.cutHz == 160.0);
    REQUIRE(hub.posted.size() == 1);
    CHECK(hub.posted[0].u.sections.block == (uint32_t)kSeamHubBlockDifference);
    CHECK(hub.posted[0].u.sections.offsetDb == 0.0);
    CHECK(hub.life[3] == kSeamHubApplied); CHECK(hub.life[4] == kSeamHubApplied);
    CHECK(hub.transitions.back().detail == "block difference");
    CHECK_FALSE(r.armed(3));
}

TEST_CASE("receiver: evicted proposal") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(9, 0);
    receiver::Row rows[3]; r.pending(rows);
    hub.evict(9);
    const receiver::Outcome o = r.applyCommon(9, context());
    CHECK_FALSE(o.changed);
    CHECK(o.message == "band-table #9 is no longer on the hub");
    CHECK(hub.posted.empty());
}

TEST_CASE("receiver: refit after the cut moved") {
    FakePort hub; receiver::Receiver r(hub);
    exchange::DiffData d{};
    for (int i = 0; i < 31; ++i) { d.valid[i] = 1; d.r0[i] = (i >= 10 && i <= 14) ? 3.0 : 0.0; }
    d.body = 1; d.cutHz = 160.0;
    CHECK(receiver::differenceStale(true, d, 1, 200.0));
    CHECK_FALSE(receiver::differenceStale(true, d, 1, 160.0));
    CHECK_FALSE(receiver::differenceStale(false, d, 2, 200.0));
    receiver::Context c = context(); c.cutHz = 200.0;
    const receiver::Outcome o = r.refitDifference(true, d, c);
    CHECK(o.changed);
    CHECK(o.hasDiff);
    CHECK(o.diff.cutHz == 200.0);
    CHECK(o.block == kSeamHubBlockDifference);
    CHECK(hub.posted.size() == 1);
    CHECK_FALSE(r.refitDifference(false, d, c).changed);
}

TEST_CASE("receiver: no hub") {
    FakePort hub; hub.up = false; receiver::Receiver r(hub);
    hub.table(1, 0);
    receiver::Row rows[3];
    CHECK(r.pending(rows) == 0);
    CHECK(r.applyCommon(1, context()).message == "HUB UNAVAILABLE");
    CHECK(r.ignore(1).message == "HUB UNAVAILABLE");
    CHECK(r.armDifference(1, context()).message == "HUB UNAVAILABLE");
    CHECK(hub.transitions.empty());
}

// Final review of plan 4: an id of 0 means "the empty block of this session",
// so neither a recalled calibration nor one the hub did not record may say 0,
// or tables measured under the empty block would be accepted against it.
TEST_CASE("receiver: calibration ids after a recall or a refused post") {
    receiver::CalIds ids;
    CHECK(ids.common() == 0); CHECK(ids.difference() == 0);
    ids.recalled();
    CHECK(ids.common() >= receiver::CalIds::kLocal);
    CHECK(ids.difference() >= receiver::CalIds::kLocal);
    CHECK(ids.common() != ids.difference());
    const uint64_t c1 = ids.common();
    ids.recalled();
    CHECK(ids.common() != c1);
    ids.applied(kSeamHubBlockCommon, 17);
    CHECK(ids.common() == 17);
    ids.applied(kSeamHubBlockDifference, 0);     // the hub refused, or was not there
    CHECK(ids.difference() >= receiver::CalIds::kLocal);
}

// The refusal fits the status row (560 px, about 84 characters of InfoFont)
// and says what to do: on 2026-11-30 it ran off the window, and Giuseppe saw
// only that DIFF did nothing.
TEST_CASE("receiver: a refused difference pair says what to do, in one row") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(1, 0);                               // D, before the common block
    hub.table(3, 1);                               // W, under common #2
    for (auto& p : hub.store) if (p.id == 3) p.u.table.decoder.commonId = 2;
    receiver::Row rows[3]; r.pending(rows);
    const receiver::Outcome o = r.armDifference(3, context());
    CHECK_FALSE(o.changed);
    CHECK(has(o.message, "common"));
    CHECK(has(o.message, "new D"));
    CHECK(o.message.size() <= 80);
    CHECK_FALSE(r.armed(3));
}

// A new table corrects the block in force, never replaces it (2026-12-04:
// nine COMMONs on S.T.ONE alternated two blocks). Measured flat under a
// block of three peaks, the target is that block: from it the fit keeps its
// three peaks, where a cold fit of the same target finds shelves
// (tools/test_seam_fit.py, test_cold_fit_finds_another_structure).
TEST_CASE("receiver: common starts from the block in force") {
    FakePort hub; receiver::Receiver r(hub);
    hub.table(7, 0);
    for (auto& b : hub.store.back().u.table.bands) b.compDb = 0.0;
    receiver::Context c = context();
    c.fs = 96000.0; c.fitLo = 110.0;
    sections::Set& in = c.inForce[receiver::kCommon];
    in.count = 3;
    in.s[0] = {sections::Type::Peak, 14500.0, 1.95, 11.0};
    in.s[1] = {sections::Type::Peak, 680.0, 0.37, -3.6};
    in.s[2] = {sections::Type::Peak, 144.0, 2.1, 4.6};
    in.gainDb = -11.0;
    const receiver::Outcome o = r.applyCommon(7, c);
    REQUIRE(o.changed);
    REQUIRE(o.set.count == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(o.set.s[i].type == sections::Type::Peak);
        // The structure, not the gains: the target is the block's shape with
        // its weighted mean taken off, a constant the sections absorb.
        CHECK(std::fabs(std::log2(o.set.s[i].hz / in.s[i].hz)) < 0.2);
    }
}

// RESET: both blocks said empty, the difference first, as the signal meets
// them; the ids come back for the owner to put in force.
TEST_CASE("receiver: clear says both blocks empty") {
    FakePort hub; receiver::Receiver r(hub);
    const receiver::Receiver::Cleared o = r.clear(context());
    REQUIRE(hub.posted.size() == 2);
    CHECK(hub.posted[0].u.sections.block == (uint32_t)kSeamHubBlockDifference);
    CHECK(hub.posted[1].u.sections.block == (uint32_t)kSeamHubBlockCommon);
    for (const auto& p : hub.posted) {
        CHECK(p.type == (uint32_t)kSeamHubSections);
        CHECK(p.u.sections.count == 0);
        CHECK(p.u.sections.offsetDb == 0.0);
    }
    CHECK(o.differenceId == hub.posted[0].id);
    CHECK(o.commonId == hub.posted[1].id);
    CHECK(has(o.message, "cleared"));

    FakePort off; off.up = false; receiver::Receiver r2(off);
    const receiver::Receiver::Cleared o2 = r2.clear(context());
    CHECK(off.posted.empty());
    CHECK(o2.commonId == 0); CHECK(o2.differenceId == 0);
    CHECK(has(o2.message, "not on the hub"));
}
