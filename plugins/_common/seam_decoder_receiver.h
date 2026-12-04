//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder_receiver.h — the decoder's side of the first
// exchange (plan 4 of the hub; spec Design 1 and 5)
//
// A decoder hears `band-table` proposals and shows the newest pending ones;
// showing one moves it to `shown` (not by the operator). Nothing it hears
// changes its sound: the gestures do, and each is one call here.
//   applyCommon      fit the common block from one D table
//   armDifference    first click on a W or D row: find the partner (the
//                    newest heard table of the other kind, same STONE),
//                    check the pair, ask for the position
//   confirmDifference  second click: fit the difference block from the pair
//   refitDifference  fit the difference block again from the stored data,
//                    moved to the cut and body in force (stale after a move)
//   ignore           the operator's no
//   clear            RESET: both blocks emptied, said as two empty
//                    `sections` proposals, so the sheet records it and a
//                    table measured before it no longer matches (2026-12-04)
// A fit says a `sections` proposal (block, count, residuals, offset, fit
// settings, the ids it came from), so the sheet records the calibration at
// every application, and moves the tables it used to `applied` with
// "block common" or "block difference". The Outcome carries the new set; the
// owner sends it to the audio thread (BASTONE's CalMailbox), never this.
//
// GUI thread only. The hub is reached through HubPort, so every rule is
// tested against a fake one (tests/seam_decoder_receiver_test.cpp); without
// the hub every gesture that needs it answers HUB UNAVAILABLE, and a refit
// from stored data still works.
// Written 2026-11-28 by the agent.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_decoder_exchange.h"
#include "seam_fit.h"
#include "seam_hub.h"
#include "seam_sections.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace Seam::receiver {

struct HubPort {
    virtual ~HubPort() = default;
    virtual bool available() const = 0;
    virtual int32_t proposals(uint64_t afterId, SeamHubProposal* out, int32_t max) = 0;
    virtual int32_t lifecycle(uint64_t id) = 0;                 // for this receiver
    virtual int32_t transition(uint64_t id, int32_t to, bool byOperator, const char* detail) = 0;
    virtual uint64_t post(SeamHubProposal& p) = 0;               // 0: refused
};

// What the decoder has in force when a gesture is made.
struct Context {
    uint32_t stoneId = 0;
    int body = 1;
    double cutHz = 160.0, fs = 48000.0;
    double fitLo = 63.0, fitHi = 16000.0, room = 200.0;
    sections::Set inForce[2];          // [0] difference, [1] common (BASTONE's order)
    uint64_t commonId = 0, differenceId = 0;
};
constexpr int kDiff = 0, kCommon = 1;
constexpr int kCommonMax = 8, kDifferenceMax = 4;   // spec, Design 5

struct Row {
    uint64_t id = 0;
    int test = 0;
    bool bypass = false, decorrelated = false, undeclared = false;
    double integrationSec = 0.0;
    int64_t postedUnixMs = 0;
};

struct Outcome {
    bool changed = false;
    int block = 0;                     // SeamHubBlock when changed
    sections::Set set;
    uint64_t sectionsId = 0;
    bool hasDiff = false;
    exchange::DiffData diff{};
    std::string message;
};

// "#12 · D · 14:32 · 646 s", with "· bypass" and "· undeclared" when they apply.
inline std::string rowText(const Row& r) {
    static const char* kMode[5] = {"N", "W", "X", "Y", "Z"};
    const char* mode = r.test == 0 && r.decorrelated ? "D" : (r.test >= 0 && r.test <= 4 ? kMode[r.test] : "?");
    const std::time_t t = (std::time_t)(r.postedUnixMs / 1000);
    std::tm tm{};
    localtime_r(&t, &tm);
    char s[96];
    std::snprintf(s, sizeof s, "#%llu \xC2\xB7 %s \xC2\xB7 %02d:%02d \xC2\xB7 %.0f s%s%s", (unsigned long long)r.id, mode,
                  tm.tm_hour, tm.tm_min, r.integrationSec, r.bypass ? " \xC2\xB7 bypass" : "",
                  r.undeclared ? " \xC2\xB7 undeclared" : "");
    return s;
}

// The difference block is stale when the cut or the body it was fitted
// under is no longer the one in force.
inline bool differenceStale(bool valid, const exchange::DiffData& d, int body, double cutHz) {
    return valid && (d.body != body || d.cutHz != cutHz);
}

// The ids a decoder says for its calibration (`commonId`, `differenceId` of
// its decoder state), which every table then carries. 0 is the empty block
// of this session; a sections proposal's id names a fit the hub recorded.
// A calibration recalled from a preset, or one whose post the hub refused,
// gets a local id instead, at or above kLocal, which no hub id reaches: a
// table measured before it never matches it, and one measured after it does
// (final review of plan 4). GUI thread.
class CalIds {
public:
    static constexpr uint64_t kLocal = 1ull << 63;
    void recalled() { common_ = next(); difference_ = next(); }
    void applied(int block, uint64_t sectionsId) {
        const uint64_t id = sectionsId ? sectionsId : next();
        (block == kSeamHubBlockCommon ? common_ : difference_) = id;
    }
    uint64_t common() const { return common_; }
    uint64_t difference() const { return difference_; }
private:
    uint64_t next() { return kLocal | ++counter_; }
    uint64_t common_ = 0, difference_ = 0, counter_ = 0;
};

class Receiver {
public:
    explicit Receiver(HubPort& hub) : hub_(hub), buf_(kChunk) {}

    // A table a gesture can use: a D (COMMON, DIFF) or a W (DIFF).
    static bool commonable(const Row& r) { return r.test == 0 && r.decorrelated; }
    static bool usable(const Row& r) { return commonable(r) || r.test == 1; }

    // The newest three heard tables that are arrived or shown and that a
    // gesture can use, newest first. X, Y, Z stay `arrived`: the sheet and
    // the files keep them, and they never push a D out of the rows.
    int pending(Row out[3]) {
        if (!hub_.available()) return 0;
        poll();
        int n = 0;
        for (auto it = seen_.rbegin(); it != seen_.rend() && n < 3; ++it) {
            const int32_t l = hub_.lifecycle(it->id);
            if (l != kSeamHubArrived && l != kSeamHubShown) continue;
            if (!usable(*it)) continue;
            if (l == kSeamHubArrived) hub_.transition(it->id, kSeamHubShown, false, nullptr);
            out[n++] = *it;
        }
        return n;
    }

    Outcome applyCommon(uint64_t id, const Context& c) {
        disarm();
        if (!hub_.available()) return said("HUB UNAVAILABLE");
        SeamHubProposal p;
        if (!fetch(id, p)) return gone(id);
        if (const char* why = exchange::checkCommon(p.u.table, c.commonId, c.differenceId, c.body, c.cutHz))
            return refused(id, why);
        const exchange::Target t = exchange::commonTarget(p.u.table, c.inForce[kCommon], c.fs, c.fitLo, c.fitHi);
        // From the block in force: a new table corrects it, never replaces it.
        fit::Section init[fit::kMaxSections];
        const int nInit = exchange::fromSet(c.inForce[kCommon], init);
        const fit::Result r = fit::solve(t.hz, t.db, t.w, t.n, c.fs, fit::Settings{kCommonMax, c.fitLo, c.fitHi, c.room},
                                         init, nInit);
        if (r.error) return refused(id, r.error);
        Outcome o;
        o.changed = true;
        o.block = kSeamHubBlockCommon;
        o.set = exchange::toSet(r, fit::headroomDb(r.s, r.count, c.fs));
        const uint64_t from[2] = {id, 0};
        o.sectionsId = say(kSeamHubBlockCommon, r, o.set.gainDb, c, from);
        hub_.transition(id, kSeamHubApplied, true, "block common");
        o.message = summary("common", r, o.set.gainDb, o.sectionsId, undeclared(p.stoneId, c.stoneId));
        return o;
    }

    Outcome armDifference(uint64_t id, const Context& c) {
        disarm();
        if (!hub_.available()) return said("HUB UNAVAILABLE");
        SeamHubProposal p;
        if (!fetch(id, p)) return gone(id);
        const bool isW = p.u.table.decoder.test == 1;
        if (!isW && !exchange::detail::isD(p.u.table)) return refused(id, "neither a W nor a D table");
        poll();
        uint64_t partner = 0;
        for (auto it = seen_.rbegin(); it != seen_.rend(); ++it) {
            if (it->id == id) continue;
            const int32_t l = hub_.lifecycle(it->id);
            if (l == kSeamHubNone || l == kSeamHubIgnored) continue;
            const bool rowW = it->test == 1, rowD = it->test == 0 && it->decorrelated;
            if ((isW && rowD) || (!isW && rowW)) {
                SeamHubProposal q;
                if (fetch(it->id, q) && q.stoneId == p.stoneId) { partner = it->id; break; }
            }
        }
        if (!partner) return said(std::string("no ") + (isW ? "D" : "W") + " table to pair with #" + num(id));
        const uint64_t w = isW ? id : partner, d = isW ? partner : id;
        SeamHubProposal pw, pd;
        if (!fetch(w, pw)) return gone(w);
        if (!fetch(d, pd)) return gone(d);
        if (const char* why = exchange::checkDifference(pw.u.table, pd.u.table, pw.stoneId, pd.stoneId, c.differenceId))
            return said("#" + num(w) + " + #" + num(d) + ": " + why);
        armedW_ = w;
        armedD_ = d;
        return said("same position for #" + num(w) + " (W) and #" + num(d) + " (D)? DIFF again to confirm");
    }

    bool armed(uint64_t id) const { return id != 0 && (id == armedW_ || id == armedD_); }
    // Forget a DIFF waiting for its second click (any other gesture does).
    void disarm() { armedW_ = armedD_ = 0; }

    Outcome confirmDifference(const Context& c) {
        const uint64_t w = armedW_, d = armedD_;
        disarm();
        if (!w || !d) return said("nothing to confirm");
        if (!hub_.available()) return said("HUB UNAVAILABLE");
        SeamHubProposal pw, pd;
        if (!fetch(w, pw)) return gone(w);
        if (!fetch(d, pd)) return gone(d);
        if (const char* why = exchange::checkDifference(pw.u.table, pd.u.table, pw.stoneId, pd.stoneId, c.differenceId))
            return said("#" + num(w) + " + #" + num(d) + ": " + why);
        const exchange::DiffData data = exchange::diffData(pw.u.table, pd.u.table, c.inForce[kDiff], c.fs);
        const uint64_t from[2] = {w, d};
        Outcome o = fitDifference(data, c, from);
        if (o.changed) {
            hub_.transition(w, kSeamHubApplied, true, "block difference");
            hub_.transition(d, kSeamHubApplied, true, "block difference");
            if (undeclared(pw.stoneId, c.stoneId)) o.message = "UNDECLARED STONE \xC2\xB7 " + o.message;
        }
        return o;
    }

    Outcome refitDifference(bool valid, const exchange::DiffData& data, const Context& c) {
        disarm();
        if (!valid) return said("no difference data to refit");
        const uint64_t from[2] = {0, 0};
        return fitDifference(exchange::moveDiffData(data, c.body, c.cutHz, c.fs), c, from);
    }

    // RESET (BASTONE, 2026-12-04): the difference block, then the common one,
    // said empty. The ids the hub gives back (0 when it is not there) are
    // the owner's to put in force with the empty sets.
    struct Cleared { uint64_t differenceId = 0, commonId = 0; std::string message; };
    Cleared clear(const Context& c) {
        disarm();
        Cleared o;
        const fit::Result empty;
        const uint64_t from[2] = {0, 0};
        if (hub_.available()) {
            o.differenceId = say(kSeamHubBlockDifference, empty, 0.0, c, from);
            o.commonId = say(kSeamHubBlockCommon, empty, 0.0, c, from);
        }
        o.message = "calibration and piece/room cleared";
        if (o.commonId) o.message += " \xC2\xB7 sections #" + num(o.differenceId) + " #" + num(o.commonId);
        else o.message += " (not on the hub)";
        return o;
    }

    Outcome ignore(uint64_t id) {
        disarm();
        if (!hub_.available()) return said("HUB UNAVAILABLE");
        if (hub_.lifecycle(id) == kSeamHubNone) return gone(id);
        hub_.transition(id, kSeamHubIgnored, true, nullptr);
        return said("band-table #" + num(id) + " ignored");
    }

private:
    static constexpr int kChunk = 8, kKeep = 32;

    // New proposals since the last poll: the band tables this decoder hears.
    void poll() {
        for (;;) {
            const int32_t n = hub_.proposals(lastId_, buf_.data(), kChunk);
            if (n <= 0) return;
            for (int32_t i = 0; i < n; ++i) {
                const SeamHubProposal& p = buf_[i];
                if (p.id > lastId_) lastId_ = p.id;
                if (p.type != (uint32_t)kSeamHubBandTable || hub_.lifecycle(p.id) == kSeamHubNone) continue;
                Row r;
                r.id = p.id;
                r.test = (int)p.u.table.decoder.test;
                r.bypass = p.u.table.decoder.bypass != 0;
                r.decorrelated = exchange::detail::isD(p.u.table);
                r.undeclared = p.stoneId == 0;
                r.integrationSec = p.u.table.integrationSec;
                r.postedUnixMs = p.postedUnixMs;
                seen_.push_back(r);
                if ((int)seen_.size() > kKeep) seen_.erase(seen_.begin());
            }
            if (n < kChunk) return;
        }
    }

    bool fetch(uint64_t id, SeamHubProposal& out) {
        if (id == 0) return false;
        return hub_.proposals(id - 1, &out, 1) == 1 && out.id == id && out.type == (uint32_t)kSeamHubBandTable;
    }

    Outcome fitDifference(const exchange::DiffData& data, const Context& c, const uint64_t from[2]) {
        const exchange::Target t = exchange::differenceTarget(data, c.fitLo, c.fitHi);
        fit::Section init[fit::kMaxSections];
        const int nInit = exchange::fromSet(c.inForce[kDiff], init);
        const fit::Result r = fit::solve(t.hz, t.db, t.w, t.n, c.fs, fit::Settings{kDifferenceMax, c.fitLo, c.fitHi, c.room},
                                         init, nInit);
        if (r.error) return said(std::string("difference: ") + r.error);
        Outcome o;
        o.changed = true;
        o.block = kSeamHubBlockDifference;
        o.set = exchange::toSet(r, 0.0);
        o.hasDiff = true;
        o.diff = data;
        o.sectionsId = hub_.available() ? say(kSeamHubBlockDifference, r, 0.0, c, from) : 0;
        o.message = summary("difference", r, 0.0, o.sectionsId, false);
        return o;
    }

    // The sections proposal the sheet records.
    uint64_t say(int block, const fit::Result& r, double offsetDb, const Context& c, const uint64_t from[2]) {
        SeamHubProposal p;
        std::memset(&p, 0, sizeof p);
        p.type = kSeamHubSections;
        p.stoneId = c.stoneId;
        SeamHubSections& s = p.u.sections;
        s.block = (uint32_t)block;
        s.count = (uint32_t)r.count;
        s.residualRmsDb = r.rmsDb;
        s.residualMaxDb = r.maxDb;
        s.offsetDb = offsetDb;
        s.fitLoHz = c.fitLo;
        s.fitHiHz = c.fitHi;
        s.roomLimitHz = c.room;
        s.fromIds[0] = from[0];
        s.fromIds[1] = from[1];
        for (int i = 0; i < r.count; ++i)
            s.sections[i] = {(uint32_t)r.s[i].type, 0u, r.s[i].hz, r.s[i].q, r.s[i].gainDb};
        return hub_.post(p);
    }

    static bool undeclared(uint32_t a, uint32_t b) { return a == 0 || b == 0; }
    static std::string num(uint64_t id) { return std::to_string((unsigned long long)id); }
    static Outcome said(const std::string& m) { Outcome o; o.message = m; return o; }
    static Outcome gone(uint64_t id) { return said("band-table #" + num(id) + " is no longer on the hub"); }
    static Outcome refused(uint64_t id, const char* why) { return said("band-table #" + num(id) + ": " + why); }
    static std::string summary(const char* block, const fit::Result& r, double gainDb, uint64_t sid, bool undecl) {
        char s[160];
        std::snprintf(s, sizeof s, "%s%s: %d sections, rms %.1f dB, max %.1f dB, gain %.1f dB%s",
                      undecl ? "UNDECLARED STONE \xC2\xB7 " : "", block, r.count, r.rmsDb, r.maxDb, gainDb,
                      sid ? "" : " (not on the hub)");
        std::string m = s;
        if (sid) m += " \xC2\xB7 sections #" + num(sid);
        return m;
    }

    HubPort& hub_;
    std::vector<SeamHubProposal> buf_;
    std::vector<Row> seen_;
    uint64_t lastId_ = 0, armedW_ = 0, armedD_ = 0;
};

} // namespace Seam::receiver
