// seam-host check. See check.h and the design:
// docs/superpowers/specs/2026-12-13-seam-host-check-design.md
#include "check.h"

#include "scenario.h"
#include "seam_layer.h"
#include "wav.h"

#include "public.sdk/source/vst/utility/stringconvert.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace seamhost {

namespace {

// ─── a small JSON writer ──────────────────────────────────────────────────

std::string jstr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", c);
                o += b;
            } else {
                o += char(c);
            }
        }
    }
    return o + "\"";
}

std::string jnum(double v) {
    if (!std::isfinite(v))
        return "null";
    char b[32];
    std::snprintf(b, sizeof b, "%.10g", v);
    return b;
}

std::string jbool(bool b) { return b ? "true" : "false"; }

// ─── what the record holds ────────────────────────────────────────────────

struct GateEntry {
    std::string check, scenario, expansion, detail;
    double rate = 0;
    int block = 0;
    bool pass = false;
};

struct GestureRecord {
    double t = 0;
    size_t sample = 0, from = 0; // where the gesture fell; where its excerpts start
    std::string what, kind, run, reference;
};

struct RunRecord {
    std::string scenario, expansion, error;
    double rate = 0;
    int block = 0;
    std::vector<GestureRecord> gestures;
    std::optional<double> signalOff;
};

// The value the state check sets a parameter to: 0.37, or for a stepped
// parameter the step nearest to it that is not the default (a host sends
// stepped parameters only on their steps; anything else is rounded by the
// processor and would read back differently from what the host set).
double testValue(const ParamInfo& p) {
    if (p.stepCount <= 0)
        return 0.37;
    const int n = p.stepCount;
    int k = int(std::lround(0.37 * n));
    if (std::fabs(double(k) / n - p.defaultNorm) < 1e-9)
        k = k + 1 <= n ? k + 1 : k - 1;
    return double(k) / n;
}

// "N bytes, first difference at byte K" for two state blobs.
std::string bytesDiff(const std::vector<char>& a, const std::vector<char>& b) {
    size_t k = 0;
    while (k < a.size() && k < b.size() && a[k] == b[k])
        ++k;
    return std::to_string(a.size()) + " bytes then " + std::to_string(b.size()) +
           ", first difference at byte " + std::to_string(k);
}

// Bit for bit, NaN included: the determinism probe asks whether two
// instances did the same thing, and two identical NaNs are the same thing.
bool sameBits(const std::vector<std::vector<float>>& a, const std::vector<std::vector<float>>& b) {
    if (a.size() != b.size())
        return false;
    for (size_t c = 0; c < a.size(); ++c)
        if (a[c].size() != b[c].size() ||
            (!a[c].empty() && std::memcmp(a[c].data(), b[c].data(), a[c].size() * sizeof(float)) != 0))
            return false;
    return true;
}

bool silent(const std::vector<std::vector<float>>& out) {
    for (auto& c : out)
        for (float s : c)
            if (s != 0.0f)
                return false;
    return true;
}

bool finite(const std::vector<std::vector<float>>& out) {
    for (auto& c : out)
        for (float s : c)
            if (!std::isfinite(s))
                return false;
    return true;
}

// First sample where two outputs differ, or -1.
long firstDifference(const std::vector<std::vector<float>>& a, const std::vector<std::vector<float>>& b,
                     size_t fromA = 0, size_t fromB = 0, size_t count = SIZE_MAX) {
    if (a.size() != b.size())
        return 0;
    for (size_t c = 0; c < a.size(); ++c) {
        const size_t n = std::min({count, a[c].size() - std::min(fromA, a[c].size()),
                                   b[c].size() - std::min(fromB, b[c].size())});
        for (size_t k = 0; k < n; ++k)
            if (!(a[c][fromA + k] == b[c][fromB + k]))
                return long(k);
    }
    return -1;
}

std::string readFile(const fs::path& p) {
    std::ifstream f(p);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

class Checker {
public:
    Checker(const CheckOptions& o) : opt(o) {}

    int go(std::string& error) {
        started = std::time(nullptr);
        module = PluginModule::load(opt.bundle, error);
        if (!module)
            return 2;
        if (!loadScenarios(error))
            return 1;
        std::error_code ec;
        fs::create_directories(opt.outDir, ec);
        if (ec) {
            error = "cannot create " + opt.outDir;
            return 2;
        }
        if (!describe(error))
            return 2;
        probes();
        for (auto& sc : scenarios)
            runScenario(sc);
        finiteGate();
        if (seam && collectHubSheets(opt.outDir, started) > 0)
            notes.push_back("hub sheets of this run copied to hub/");
        if (!writeJson(error))
            return 2;
        for (auto& g : gate)
            if (!g.pass)
                return 4;
        return 0;
    }

private:
    const CheckOptions& opt;
    std::shared_ptr<PluginModule> module;
    std::vector<Scenario> scenarios;
    std::time_t started = 0;
    bool seam = false, deterministic = true, sideBySideDiffers = false;
    std::optional<ParamID> bypass, power;
    std::vector<ParamInfo> params;
    std::vector<BusInfo> inputs, outputs;
    uint32 latency = 0, tail = 0;
    std::vector<std::string> paramTable; // JSON objects
    std::vector<RunRecord> runs;
    std::vector<GateEntry> gate;
    std::vector<std::string> notes;
    int runCounter = 0;
    size_t outputsJudged = 0;
    std::vector<std::string> nonFinite; // where NaN or Inf came out

    // `finite` covers every output the plugin produces in this check.
    void judgeFinite(const std::vector<std::vector<float>>& out, const std::string& where) {
        ++outputsJudged;
        if (!finite(out))
            nonFinite.push_back(where);
    }

    void finiteGate() {
        GateEntry g;
        g.check = "finite";
        g.scenario = "(every output)";
        g.pass = nonFinite.empty();
        g.detail = std::to_string(outputsJudged) + " outputs";
        if (!nonFinite.empty()) {
            g.detail += ", NaN or Inf in " + std::to_string(nonFinite.size()) + ": ";
            for (size_t k = 0; k < nonFinite.size() && k < 3; ++k)
                g.detail += (k ? "; " : "") + nonFinite[k];
        }
        gate.insert(gate.begin(), g);
    }

    bool loadScenarios(std::string& error) {
        std::vector<fs::path> files;
        std::error_code ec;
        for (auto& e : fs::directory_iterator(opt.scenarioDir, ec))
            if (e.path().extension() == ".scn")
                files.push_back(e.path());
        if (ec) {
            error = "cannot read scenarios in " + opt.scenarioDir;
            return false;
        }
        std::sort(files.begin(), files.end());
        for (auto& f : files) {
            auto sc = parseScenario(readFile(f), f.filename().string(), error);
            if (!sc)
                return false;
            scenarios.push_back(*sc);
        }
        return true;
    }

    bool describe(std::string& error) {
        auto inst = module->create(error);
        if (!inst)
            return false;
        seam = isSeam(*module);
        params = inst->params();
        inputs = inst->inputs();
        outputs = inst->outputs();
        if (outputs.empty()) {
            error = module->name() + " has no audio output";
            return false;
        }
        for (auto& p : params)
            if (p.flags & ParameterInfo::kIsBypass)
                bypass = p.id;
        if (seam)
            power = powerParam(*inst);
        if (inst->setup(48000, 512) && inst->setActive(true)) {
            latency = inst->latency();
            tail = inst->tail();
        }
        for (auto& p : params) {
            std::vector<double> norms;
            if (p.stepCount >= 1 && p.stepCount <= 8)
                for (int k = 0; k <= p.stepCount; ++k)
                    norms.push_back(double(k) / p.stepCount);
            else
                norms = {0.0, 0.25, 0.5, 0.75, 1.0};
            std::string shown;
            for (double n : norms) {
                String128 s{};
                std::string text;
                double back = -1;
                if (inst->controller()->getParamStringByValue(p.id, n, s) == kResultOk) {
                    text = VST3::StringConvert::convert(s);
                    ParamValue v = 0;
                    if (inst->controller()->getParamValueByString(p.id, s, v) == kResultOk)
                        back = v;
                }
                if (!shown.empty())
                    shown += ",";
                shown += "{\"norm\":" + jnum(n) + ",\"text\":" + jstr(text) +
                         ",\"roundtrip\":" + (back < 0 ? std::string("null") : jnum(back)) + "}";
            }
            paramTable.push_back("{\"id\":" + std::to_string(p.id) + ",\"title\":" + jstr(p.title) +
                                 ",\"units\":" + jstr(p.units) + ",\"stepCount\":" + std::to_string(p.stepCount) +
                                 ",\"default\":" + jnum(p.defaultNorm) + ",\"flags\":" + std::to_string(p.flags) +
                                 ",\"shown\":[" + shown + "]}");
        }
        return true;
    }

    ParamChanges operatingPoint() const {
        ParamChanges c;
        if (power)
            c.push_back({*power, 1.0});
        return c;
    }

    RunPlan basePlan(const SignalSpec& signal, double length, double rate, int block) const {
        RunPlan p;
        p.signal = signal;
        p.length = length;
        p.rate = rate;
        p.block = block;
        p.operatingPoint = operatingPoint();
        p.bypassParam = bypass;
        p.powerParam = power;
        return p;
    }

    void probes() {
        SignalSpec pink;
        pink.kind = SignalSpec::Pink;
        pink.dbfs = -18;
        auto plan = basePlan(pink, 2.0, 48000, 512);
        auto a = render(*module, plan, opt.faults);
        auto b = render(*module, plan, opt.faults);
        judgeFinite(a.out, "determinism probe");
        judgeFinite(b.out, "determinism probe");
        if (!a.error.empty() || !b.error.empty()) {
            notes.push_back("determinism probe failed: " + (a.error.empty() ? b.error : a.error));
        } else {
            deterministic = sameBits(a.out, b.out);
            if (!deterministic)
                notes.push_back("not deterministic: two fresh instances differ; sample-exact checks other than finite are skipped");
            if (silent(a.out))
                notes.insert(notes.begin(),
                             std::string("silent at the operating point: ") +
                                 (module->isGenerator() ? "no output at all" : "pink noise in, silence out") +
                                 "; the checks compare silence with silence");
        }
        sideBySideDiffers = sideBySide(pink);
    }

    // Two instances alive together on the same signal, 1 s. Reported only.
    bool sideBySide(const SignalSpec& spec) {
        std::string error;
        auto a = module->create(error), b = module->create(error);
        if (!a || !b)
            return false;
        for (auto* i : {a.get(), b.get()}) {
            if (!i->setup(48000, 512) || !i->setActive(true) || !i->setProcessing(true))
                return false;
            i->setTransport(true);
        }
        auto sig = signalAt(spec, 48000, 0);
        const int inCh = inputs.empty() ? 0 : inputs[0].channels, outCh = outputs[0].channels;
        std::vector<float> mono(512);
        std::vector<std::vector<float>> in(size_t(inCh), std::vector<float>(512));
        std::vector<std::vector<float>> oa(size_t(outCh), std::vector<float>(512)), ob = oa;
        bool differs = false;
        for (int blk = 0; blk < 94; ++blk) {
            sig->render(mono.data(), 512);
            std::vector<const float*> ip;
            for (auto& c : in) {
                c = mono;
                ip.push_back(c.data());
            }
            std::vector<float*> pa, pb;
            for (int c = 0; c < outCh; ++c) {
                pa.push_back(oa[size_t(c)].data());
                pb.push_back(ob[size_t(c)].data());
            }
            const auto first = blk == 0 ? operatingPoint() : ParamChanges{};
            a->process(ip.data(), pa.data(), 512, first);
            b->process(ip.data(), pb.data(), 512, first);
            differs = differs || oa != ob;
        }
        return differs;
    }

    bool when(const Scenario& sc) {
        for (auto& w : sc.when) {
            const bool ok = (w == "generator" && module->isGenerator()) || (w == "seam" && seam) ||
                            (w == "bypass" && bypass.has_value());
            if (!ok) {
                notes.push_back(sc.file + ": skipped, the plugin is not '" + w + "'");
                return false;
            }
        }
        return true;
    }

    struct Expansion {
        std::string label;
        std::vector<RunGesture> gestures;
    };

    // Resolves `*` (one parameter, or one bus, per expansion) and drops what
    // this plugin cannot take, noting each.
    std::vector<Expansion> expand(const Scenario& sc) {
        bool starParam = false, starIn = false, starOut = false;
        for (auto& g : sc.gestures) {
            if (g.what == "param" && g.args[0] == "*")
                starParam = true;
            if (g.what == "bus" && g.args[1] == "*")
                (g.args[0] == "in" ? starIn : starOut) = true;
        }
        std::vector<std::string> paramIds{""}, inIdx{""}, outIdx{""};
        if (starParam) {
            paramIds.clear();
            for (auto& p : params)
                if (!(p.flags & (ParameterInfo::kIsReadOnly | ParameterInfo::kIsBypass)))
                    paramIds.push_back(std::to_string(p.id));
            if (paramIds.empty()) {
                notes.push_back(sc.file + ": no parameter to move, nothing run");
                return {};
            }
        }
        auto busList = [&](size_t n, std::vector<std::string>& v, const char* dir) {
            v.clear();
            for (size_t k = 0; k < n; ++k)
                v.push_back(std::to_string(k));
            if (v.empty())
                notes.push_back(sc.file + ": no " + dir + " bus, nothing run");
        };
        if (starIn)
            busList(inputs.size(), inIdx, "input");
        if (starOut)
            busList(outputs.size(), outIdx, "output");
        if (inIdx.empty() || outIdx.empty())
            return {};

        std::vector<Expansion> out;
        for (auto& pid : paramIds)
            for (auto& bi : inIdx)
                for (auto& bo : outIdx) {
                    Expansion e;
                    if (!pid.empty())
                        e.label += "param=" + pid;
                    if (!bi.empty())
                        e.label += std::string(e.label.empty() ? "" : " ") + "bus in=" + bi;
                    if (!bo.empty())
                        e.label += std::string(e.label.empty() ? "" : " ") + "bus out=" + bo;
                    bool dropped = false;
                    for (auto& g : sc.gestures) {
                        RunGesture r;
                        r.t = g.t;
                        r.what = g.what;
                        r.args = g.args;
                        if (g.what == "param" && r.args[0] == "*")
                            r.args[0] = pid;
                        if (g.what == "bus" && r.args[1] == "*")
                            r.args[1] = r.args[0] == "in" ? bi : bo;
                        if (g.what == "bus") {
                            const size_t idx = size_t(std::atoi(r.args[1].c_str()));
                            if (idx >= (r.args[0] == "in" ? inputs.size() : outputs.size())) {
                                dropped = true;
                                continue;
                            }
                        }
                        if ((g.what == "bypass" && !bypass) || (g.what == "power" && !power)) {
                            dropped = true;
                            continue;
                        }
                        if (opt.gateOnly && g.what == "param" && r.args.size() > 1 && r.args[1] == "walk") {
                            dropped = true;
                            continue;
                        }
                        r.label = r.what;
                        for (auto& a : r.args)
                            r.label += " " + a;
                        e.gestures.push_back(r);
                    }
                    if (dropped)
                        notes.push_back(sc.file + (e.label.empty() ? "" : " [" + e.label + "]") +
                                        ": gestures this plugin cannot take were dropped");
                    out.push_back(e);
                }
        return out;
    }

    std::string excerpt(const std::string& id, const std::string& tag, const std::vector<std::vector<float>>& out,
                        size_t from, size_t to, double rate) {
        std::vector<std::vector<float>> part;
        for (auto& c : out) {
            const size_t a = std::min(from, c.size()), b = std::min(to, c.size());
            part.emplace_back(c.begin() + long(a), c.begin() + long(b));
        }
        const std::string name = id + "-" + tag + ".wav";
        std::string error;
        if (!writeWav((fs::path(opt.outDir) / name).string(), part, rate, error)) {
            notes.push_back(error);
            return "";
        }
        return name;
    }

    void addGate(const std::string& check, const RunPlan& plan, bool pass, const std::string& detail) {
        GateEntry g;
        g.check = check;
        g.scenario = plan.scenario;
        g.expansion = plan.expansion;
        g.rate = plan.rate;
        g.block = plan.block;
        g.pass = pass;
        g.detail = detail;
        gate.push_back(g);
    }

    bool wants(const Scenario& sc, const char* check) const {
        return std::find(sc.expects.begin(), sc.expects.end(), check) != sc.expects.end();
    }

    void runScenario(const Scenario& sc) {
        if (opt.gateOnly && sc.expects.empty()) {
            notes.push_back(sc.file + ": report-only, not run with --gate");
            return;
        }
        if (!when(sc))
            return;
        const auto expansions = expand(sc);
        for (auto& ex : expansions)
            for (double rate : sc.rates) {
                RunOutput firstBlockRun;
                for (size_t bi = 0; bi < sc.blocks.size(); ++bi) {
                    RunPlan plan = basePlan(sc.signal, sc.length, rate, sc.blocks[bi]);
                    plan.scenario = sc.name;
                    plan.expansion = ex.label;
                    plan.gestures = ex.gestures;
                    auto run = oneRun(sc, plan);
                    if (wants(sc, "block-invariant") && deterministic) {
                        if (bi == 0) {
                            firstBlockRun = std::move(run);
                        } else if (!run.error.empty() || !firstBlockRun.error.empty()) {
                            addGate("block-invariant", plan, false,
                                    "a run failed: " + (run.error.empty() ? firstBlockRun.error : run.error));
                        } else {
                            const long d = firstDifference(run.out, firstBlockRun.out);
                            const bool same = d < 0 && run.out.size() == firstBlockRun.out.size() &&
                                              (run.out.empty() || run.out[0].size() == firstBlockRun.out[0].size());
                            addGate("block-invariant", plan, same,
                                    same ? "" : "differs from block " + std::to_string(sc.blocks[0]) +
                                                    (d >= 0 ? " at sample " + std::to_string(d) : " in length"));
                        }
                    }
                }
                if (wants(sc, "input-unread"))
                    inputUnread(sc, ex, rate);
                if (wants(sc, "state-roundtrip"))
                    stateRoundtrip(sc, ex, rate);
            }
        if (!deterministic)
            for (auto* c : {"fresh-return", "input-unread", "state-roundtrip", "block-invariant"})
                if (wants(sc, c))
                    notes.push_back(sc.file + ": " + c + " skipped (not deterministic)");
    }

    // One run (and its reference); finite and fresh-return judged here.
    RunOutput oneRun(const Scenario& sc, const RunPlan& plan) {
        char idb[16];
        std::snprintf(idb, sizeof idb, "r%03d", ++runCounter);
        const std::string id = idb;
        RunRecord rec;
        rec.scenario = sc.name;
        rec.expansion = plan.expansion;
        rec.rate = plan.rate;
        rec.block = plan.block;
        auto run = render(*module, plan, opt.faults);
        rec.error = run.error;
        rec.signalOff = run.signalOff;
        RunOutput ref;
        if (!plan.gestures.empty()) {
            RunPlan rp = plan;
            rp.gestures.clear();
            ref = render(*module, rp, opt.faults);
        }
        for (size_t k = 0; k < run.marks.size(); ++k) {
            const auto& m = run.marks[k];
            GestureRecord g;
            g.t = m.gesture.t;
            g.what = m.gesture.label;
            g.kind = m.clearing ? "clearing" : "preserving";
            // The segment the gesture's excerpt lives in: after a rate
            // change the reference (which never changed rate) has no match.
            size_t segStart = 0;
            double segRate = plan.rate;
            bool rateChanged = false;
            for (auto& s : run.segments)
                if (s.start <= m.sample) {
                    segStart = s.start;
                    segRate = s.rate;
                    rateChanged = s.start > 0;
                }
            const size_t pre = size_t(std::llround(0.1 * segRate));
            const size_t from = m.sample >= segStart + pre ? m.sample - pre : segStart;
            // 0.5 s after the gesture is enough for a click and for most
            // returns; after `signal off` the residue of a reverb needs more.
            const double post = m.gesture.what == "signal" && m.gesture.args[0] == "off" ? 2.0 : 0.5;
            const size_t to = std::max(from, std::min(m.until, m.sample + size_t(std::llround(post * segRate))));
            g.sample = m.sample;
            g.from = from;
            const std::string tag = "g" + std::to_string(k);
            g.run = excerpt(id, tag + "-run", run.out, from, to, segRate);
            if (!ref.out.empty() && !rateChanged) {
                // A gesture that changed nothing: one file serves both.
                if (firstDifference(run.out, ref.out, from, from, to - from) < 0)
                    g.reference = g.run;
                else
                    g.reference = excerpt(id, tag + "-ref", ref.out, from, to, segRate);
            }
            rec.gestures.push_back(g);
        }
        if (rec.gestures.empty() && run.error.empty()) {
            // No gesture: keep the first 0.5 s, so the report can hear the sound.
            const size_t to = size_t(std::llround(std::min(0.5, plan.length) * plan.rate));
            GestureRecord g;
            g.what = "none";
            g.kind = "none";
            g.run = excerpt(id, "run", run.out, 0, to, plan.rate);
            rec.gestures.push_back(g);
        }

        const std::string where = sc.name + (plan.expansion.empty() ? "" : " [" + plan.expansion + "]") +
                                  " at " + std::to_string(int(plan.rate)) + "/" + std::to_string(plan.block);
        judgeFinite(run.out, where);
        if (!ref.out.empty())
            judgeFinite(ref.out, where + " (reference)");
        if (wants(sc, "fresh-return") && deterministic && !run.error.empty()) {
            notes.push_back(sc.file + " " + where + ": fresh-return not judged, the run failed: " + run.error);
        } else if (wants(sc, "fresh-return") && deterministic) {
            bool any = false;
            for (auto& m : run.marks) {
                if (!m.restart)
                    continue;
                any = true;
                if (m.walking) {
                    notes.push_back(sc.file + ": fresh-return at " + jnum(m.gesture.t) + " s skipped, a walk was in progress");
                    continue;
                }
                double rate = plan.rate;
                for (auto& s : run.segments)
                    if (s.start <= m.sample)
                        rate = s.rate;
                std::string error;
                auto fresh = renderFresh(*module, plan, m, rate, m.until - m.sample, error);
                judgeFinite(fresh, where + " (fresh instance)");
                const long d = error.empty() ? firstDifference(run.out, fresh, m.sample, 0, m.until - m.sample) : 0;
                addGate("fresh-return", plan, error.empty() && d < 0,
                        !error.empty() ? error
                        : d < 0       ? "after " + m.gesture.label + " at " + jnum(m.gesture.t) + " s"
                                      : "after " + m.gesture.label + " at " + jnum(m.gesture.t) +
                                      " s, differs from a fresh instance at sample " + std::to_string(d));
            }
            if (!any)
                notes.push_back(sc.file + ": expects fresh-return but no gesture restarts the plugin");
        }
        runs.push_back(rec);
        return run;
    }

    void inputUnread(const Scenario& sc, const Expansion& ex, double rate) {
        if (!module->isGenerator()) {
            notes.push_back(sc.file + ": input-unread applies to generators only");
            return;
        }
        if (!deterministic)
            return;
        RunPlan noisy = basePlan(sc.signal, sc.length, rate, sc.blocks[0]);
        noisy.scenario = sc.name;
        noisy.expansion = ex.label;
        noisy.gestures = ex.gestures;
        noisy.signal = SignalSpec{SignalSpec::White, 0, -6, 11};
        RunPlan quiet = noisy;
        quiet.signal = SignalSpec{};
        Faults none;
        auto a = render(*module, noisy, opt.faults);
        auto b = render(*module, quiet, none);
        judgeFinite(a.out, sc.name + " (noise in)");
        const long d = firstDifference(a.out, b.out);
        addGate("input-unread", noisy, a.error.empty() && b.error.empty() && d < 0,
                d < 0 ? "" : "white noise in changes the output from sample " + std::to_string(d));
    }

    void stateRoundtrip(const Scenario& sc, const Expansion& ex, double rate) {
        if (!deterministic)
            return;
        RunPlan plan = basePlan(sc.signal, sc.length, rate, sc.blocks[0]);
        plan.scenario = sc.name;
        plan.expansion = ex.label;
        std::string error, detail;
        std::vector<char> comp, ctrl, comp2, ctrl2;
        std::vector<std::pair<ParamID, double>> before;
        bool ok = false;
        do {
            auto a = module->create(error);
            if (!a || !a->setup(rate, plan.block) || !a->setActive(true) || !a->setProcessing(true)) {
                detail = "cannot start the first instance";
                break;
            }
            a->setTransport(true);
            ParamChanges set = operatingPoint();
            for (auto& p : params)
                if (!(p.flags & (ParameterInfo::kIsReadOnly | ParameterInfo::kIsBypass)) && (!power || p.id != *power))
                    set.push_back({p.id, testValue(p)});
            const int inCh = inputs.empty() ? 0 : inputs[0].channels, outCh = outputs[0].channels;
            std::vector<std::vector<float>> in(size_t(inCh), std::vector<float>(size_t(plan.block)));
            std::vector<std::vector<float>> out(size_t(outCh), std::vector<float>(size_t(plan.block)));
            std::vector<const float*> ip;
            std::vector<float*> op;
            for (auto& c : in)
                ip.push_back(c.data());
            for (auto& c : out)
                op.push_back(c.data());
            a->process(ip.data(), op.data(), plan.block, set);
            if (!a->getState(comp, ctrl)) {
                detail = "getState failed";
                break;
            }
            for (auto& p : params)
                before.push_back({p.id, a->controller()->getParamNormalized(p.id)});
            a.reset();
            const auto& loaded = comp;
            auto b = module->create(error);
            if (!b || !b->setup(rate, plan.block)) {
                detail = "cannot start the second instance";
                break;
            }
            if (!b->setState(loaded, ctrl)) {
                detail = "setState refused the saved state";
                break;
            }
            if (!b->getState(comp2, ctrl2)) {
                detail = "getState after load failed";
                break;
            }
            // The "state" fault: a state that does not survive the round trip.
            if (opt.faults.name == "state" && !comp2.empty())
                comp2[comp2.size() / 2] ^= 0x5a;
            if (comp2 != comp) {
                detail = "component state differs after save, load, save: " + bytesDiff(comp, comp2);
                break;
            }
            if (ctrl2 != ctrl) {
                detail = "controller state differs after save, load, save: " + bytesDiff(ctrl, ctrl2);
                break;
            }
            for (auto& [id, v] : before)
                if (std::fabs(b->controller()->getParamNormalized(id) - v) >= 1e-6) {
                    detail = "parameter " + std::to_string(id) + " reads back " +
                             jnum(b->controller()->getParamNormalized(id)) + " instead of " + jnum(v);
                    break;
                }
            ok = detail.empty();
        } while (false);
        addGate("state-roundtrip", plan, ok, detail);
    }

    bool writeJson(std::string& error) {
        std::ostringstream j;
        auto busJson = [](const std::vector<BusInfo>& v) {
            std::string s = "[";
            for (size_t k = 0; k < v.size(); ++k)
                s += std::string(k ? "," : "") + "{\"name\":" + jstr(v[k].name) + ",\"channels\":" +
                     std::to_string(v[k].channels) + ",\"arrangement\":" + std::to_string(v[k].arrangement) + "}";
            return s + "]";
        };
        j << "{\n\"plugin\":{\"name\":" << jstr(module->name()) << ",\"bundle\":" << jstr(opt.bundle)
          << ",\"vendor\":" << jstr(module->vendor()) << ",\"subcategories\":" << jstr(module->subCategories())
          << ",\"seam\":" << jbool(seam) << ",\"generator\":" << jbool(module->isGenerator())
          << ",\"deterministic\":" << jbool(deterministic) << ",\"latency\":" << latency
          << ",\"tail\":" << (tail == kInfiniteTail ? std::string("\"infinite\"") : std::to_string(tail))
          << ",\"inputs\":" << busJson(inputs) << ",\"outputs\":" << busJson(outputs) << ",\"params\":[";
        for (size_t k = 0; k < paramTable.size(); ++k)
            j << (k ? "," : "") << "\n  " << paramTable[k];
        j << "]},\n\"runs\":[";
        for (size_t k = 0; k < runs.size(); ++k) {
            auto& r = runs[k];
            j << (k ? "," : "") << "\n {\"scenario\":" << jstr(r.scenario) << ",\"expansion\":" << jstr(r.expansion)
              << ",\"rate\":" << jnum(r.rate) << ",\"block\":" << r.block << ",\"error\":" << jstr(r.error)
              << ",\"signal_off\":" << (r.signalOff ? jnum(*r.signalOff) : "null") << ",\"gestures\":[";
            for (size_t g = 0; g < r.gestures.size(); ++g) {
                auto& x = r.gestures[g];
                j << (g ? "," : "") << "{\"t\":" << jnum(x.t) << ",\"sample\":" << x.sample
                  << ",\"from\":" << x.from << ",\"what\":" << jstr(x.what)
                  << ",\"kind\":" << jstr(x.kind) << ",\"run\":" << jstr(x.run) << ",\"reference\":"
                  << (x.reference.empty() ? "null" : jstr(x.reference)) << "}";
            }
            j << "]}";
        }
        j << "],\n\"gate\":[";
        for (size_t k = 0; k < gate.size(); ++k) {
            auto& g = gate[k];
            j << (k ? "," : "") << "\n {\"check\":" << jstr(g.check) << ",\"scenario\":" << jstr(g.scenario)
              << ",\"expansion\":" << jstr(g.expansion) << ",\"rate\":" << jnum(g.rate) << ",\"block\":" << g.block
              << ",\"pass\":" << jbool(g.pass) << ",\"detail\":" << jstr(g.detail) << "}";
        }
        j << "],\n\"probes\":{\"deterministic\":" << jbool(deterministic)
          << ",\"side_by_side_differs\":" << jbool(sideBySideDiffers) << "},\n\"notes\":[";
        for (size_t k = 0; k < notes.size(); ++k)
            j << (k ? "," : "") << "\n " << jstr(notes[k]);
        j << "]\n}\n";
        const fs::path path = fs::path(opt.outDir) / "check.json";
        const fs::path tmp = fs::path(opt.outDir) / "check.json.tmp";
        {
            std::ofstream f(tmp, std::ios::trunc);
            f << j.str();
            if (!f) {
                error = "cannot write " + tmp.string();
                return false;
            }
        }
        std::error_code ec;
        fs::rename(tmp, path, ec);
        if (ec) {
            error = "cannot write " + path.string();
            return false;
        }
        return true;
    }
};

} // namespace

int check(const CheckOptions& options, std::string& error) {
    Checker c(options);
    return c.go(error);
}

} // namespace seamhost
