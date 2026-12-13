// seam-host — the engine. See engine.h.
#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

using Steinberg::Vst::ParamID;

namespace seamhost {

std::unique_ptr<Signal> signalAt(const SignalSpec& spec, double rate, double t) {
    auto s = std::make_unique<Signal>(spec, rate);
    // Noise is a recurrence: the only way to a point in it is through it.
    size_t skip = size_t(std::llround(t * rate));
    std::vector<float> scratch(4096);
    while (skip > 0) {
        const int n = int(std::min<size_t>(skip, scratch.size()));
        s->render(scratch.data(), n);
        skip -= size_t(n);
    }
    return s;
}

namespace {

struct Walk {
    ParamID id;
    double from, to, t0, dur;
};

// Bring a fresh instance to the operating point at `rate` / `block`.
std::unique_ptr<Instance> startInstance(PluginModule& m, double rate, int block, std::string& error) {
    auto inst = m.create(error);
    if (!inst)
        return nullptr;
    if (!inst->setup(rate, block) || !inst->setActive(true) || !inst->setProcessing(true)) {
        error = "cannot activate " + m.name() + " at " + std::to_string(int(rate)) + " Hz";
        return nullptr;
    }
    inst->setTransport(true);
    return inst;
}

class Runner {
public:
    Runner(PluginModule& m, const RunPlan& p, const Faults& f) : module(m), plan(p), faults(f) {}

    RunOutput go() {
        rate = plan.rate;
        inst = startInstance(module, rate, plan.block, result.error);
        if (!inst)
            return std::move(result);
        inCh = inst->inputs().empty() ? 0 : inst->inputs()[0].channels;
        outCh = inst->outputs().empty() ? 0 : inst->outputs()[0].channels;
        result.out.assign(size_t(outCh), {});
        result.segments.push_back({0, rate, 0.0});
        signal = signalAt(plan.signal, rate, 0.0);
        pending = plan.operatingPoint;

        for (size_t k = 0; k < plan.gestures.size() && result.error.empty(); ++k) {
            const auto& g = plan.gestures[k];
            renderTo(g.t);
            if (result.error.empty())
                apply(g, k + 1 == plan.gestures.size());
        }
        if (result.error.empty())
            renderTo(plan.length);
        // Every exit comes through here: a mark's window ends at the next
        // mark or where the output ends, also when the run stopped early.
        for (size_t k = 0; k < result.marks.size(); ++k)
            result.marks[k].until = std::max(result.marks[k].sample,
                                             k + 1 < result.marks.size() ? result.marks[k + 1].sample : pos);
        return std::move(result);
    }

private:
    PluginModule& module;
    const RunPlan& plan;
    const Faults& faults;
    RunOutput result;
    std::unique_ptr<Instance> inst;
    std::unique_ptr<Signal> signal;
    double rate = 48000;
    int inCh = 0, outCh = 0;
    size_t pos = 0;           // samples rendered so far
    bool active = true, processing = true, signalOn = true, playing = true;
    bool firstBlock = true;
    ParamChanges pending;
    std::vector<Walk> walks;

    size_t sampleAt(double t) const {
        const auto& s = result.segments.back();
        return s.start + size_t(std::llround((t - s.t0) * s.rate));
    }
    double timeAt(size_t sample) const {
        const auto& s = result.segments.back();
        return s.t0 + double(sample - s.start) / s.rate;
    }

    void renderTo(double t) {
        const size_t target = sampleAt(t);
        std::vector<std::vector<float>> in(static_cast<size_t>(inCh)), out(static_cast<size_t>(outCh));
        std::vector<float> mono;
        while (pos < target && result.error.empty()) {
            const int n = int(std::min<size_t>(size_t(plan.block), target - pos));
            mono.resize(size_t(n));
            signal->render(mono.data(), n);
            if (!signalOn)
                std::fill(mono.begin(), mono.end(), 0.0f);
            std::vector<const float*> ip;
            std::vector<float*> op;
            for (int c = 0; c < inCh; ++c) {
                in[size_t(c)] = mono;
                ip.push_back(in[size_t(c)].data());
            }
            for (int c = 0; c < outCh; ++c) {
                out[size_t(c)].assign(size_t(n), 0.0f);
                op.push_back(out[size_t(c)].data());
            }
            if (active && processing) {
                ParamChanges changes;
                changes.swap(pending);
                const double now = timeAt(pos);
                for (auto it = walks.begin(); it != walks.end();) {
                    const double x = std::clamp((now - it->t0) / it->dur, 0.0, 1.0);
                    changes.push_back({it->id, it->from + (it->to - it->from) * x});
                    it = x >= 1.0 ? walks.erase(it) : it + 1;
                }
                const bool injected = faults.name == "blockfail" && plan.block != 512 && !firstBlock;
                if (injected || !inst->process(ip.data(), op.data(), n, changes)) {
                    result.error = "process failed at " + std::to_string(now) + " s";
                    return;
                }
                injectBlockFaults(in, out, n);
            }
            for (int c = 0; c < outCh; ++c)
                result.out[size_t(c)].insert(result.out[size_t(c)].end(), out[size_t(c)].begin(),
                                             out[size_t(c)].end());
            pos += size_t(n);
            firstBlock = false;
        }
    }

    void injectBlockFaults(std::vector<std::vector<float>>& in, std::vector<std::vector<float>>& out, int n) {
        if (outCh == 0)
            return;
        if (faults.name == "nan" && firstBlock)
            out[0][0] = std::nanf("");
        if (faults.name == "block" && firstBlock && plan.block != 512)
            out[0][0] += 1e-3f;
        if (faults.name == "silent")
            for (auto& c : out)
                std::fill(c.begin(), c.begin() + n, 0.0f);
        if (faults.name == "input" && module.isGenerator() && inCh > 0)
            for (int k = 0; k < n; ++k)
                out[0][size_t(k)] += 0.5f * in[0][size_t(k)];
    }

    void mark(const RunGesture& g, bool clearing, bool restart) {
        GestureMark m;
        m.gesture = g;
        m.sample = pos;
        m.clearing = clearing;
        m.restart = restart;
        m.walking = !walks.empty();
        m.signalOn = signalOn;
        m.playing = playing;
        m.position = inst->position();
        if (restart && !inst->getState(m.stateComponent, m.stateController))
            result.error = "getState failed at " + std::to_string(g.t) + " s";
        result.marks.push_back(std::move(m));
    }

    void apply(const RunGesture& g, bool last) {
        const auto& a = g.args;
        auto fail = [&](const std::string& what) { result.error = what + " failed at " + std::to_string(g.t) + " s"; };
        // The "gesture" fault: the last gesture of a run with several fails,
        // as a plugin refusing a sample rate would.
        if (faults.name == "gesture" && last && !result.marks.empty())
            return fail(g.what + " (injected)");
        if (g.what == "signal") {
            signalOn = a[0] == "on";
            if (!signalOn)
                result.signalOff = g.t;
            mark(g, false, false);
        } else if (g.what == "transport") {
            playing = a[0] == "play";
            inst->setTransport(playing);
            mark(g, false, false);
        } else if (g.what == "processing") {
            processing = a[0] == "on";
            if (active && !inst->setProcessing(processing))
                return fail("setProcessing");
            mark(g, false, false);
        } else if (g.what == "active") {
            active = a[0] == "on";
            if (!inst->setActive(active) || (active && processing && !inst->setProcessing(true)))
                return fail("setActive");
            mark(g, true, active);
        } else if (g.what == "bus") {
            const bool on = a[2] == "on";
            if (!inst->setActive(false) || !inst->activateBus(a[0] == "in", std::atoi(a[1].c_str()), on) ||
                !inst->setActive(true) || (processing && !inst->setProcessing(true)))
                return fail("bus " + a[0]);
            mark(g, true, on);
        } else if (g.what == "rate") {
            const double r = std::atof(a[0].c_str());
            if (!inst->setActive(false) || !inst->setup(r, plan.block) || !inst->setActive(true) ||
                (processing && !inst->setProcessing(true)))
                return fail("rate");
            rate = r;
            result.segments.push_back({pos, rate, g.t});
            signal = signalAt(plan.signal, rate, g.t);
            mark(g, true, true);
        } else if (g.what == "bypass" || g.what == "power") {
            const auto id = g.what == "bypass" ? plan.bypassParam : plan.powerParam;
            if (id)
                pending.push_back({*id, a[0] == "on" ? 1.0 : 0.0});
            mark(g, false, false);
        } else if (g.what == "param") {
            const ParamID id = ParamID(std::strtoul(a[0].c_str(), nullptr, 10));
            if (a[1] == "walk") {
                walks.push_back({id, std::atof(a[2].c_str()), std::atof(a[3].c_str()), g.t, std::atof(a[4].c_str())});
            } else {
                double v = 0;
                if (a[1] == "default") {
                    for (auto& p : inst->params())
                        if (p.id == id)
                            v = p.defaultNorm;
                } else {
                    v = std::atof(a[1].c_str());
                }
                pending.push_back({id, v});
            }
            mark(g, false, false);
        }
    }

};

} // namespace

RunOutput render(PluginModule& module, const RunPlan& plan, const Faults& faults) {
    Runner r(module, plan, faults);
    RunOutput o = r.go();
    if (faults.name == "return" && o.error.empty())
        for (auto& m : o.marks)
            if (m.restart && !o.out.empty() && m.sample < o.out[0].size()) {
                o.out[0][m.sample] += 1e-3f;
                break;
            }
    return o;
}

std::vector<std::vector<float>> renderFresh(PluginModule& module, const RunPlan& plan,
                                            const GestureMark& mark, double rate,
                                            size_t frames, std::string& error) {
    auto inst = module.create(error);
    if (!inst)
        return {};
    if (!inst->setup(rate, plan.block) || !inst->setState(mark.stateComponent, mark.stateController) ||
        !inst->setActive(true) || !inst->setProcessing(true)) {
        error = "cannot restore a fresh " + module.name();
        return {};
    }
    inst->setTransport(mark.playing);
    inst->setPosition(mark.position);
    const int inCh = inst->inputs().empty() ? 0 : inst->inputs()[0].channels;
    const int outCh = inst->outputs().empty() ? 0 : inst->outputs()[0].channels;
    auto signal = signalAt(plan.signal, rate, mark.gesture.t);
    std::vector<std::vector<float>> result(static_cast<size_t>(outCh));
    std::vector<std::vector<float>> in(static_cast<size_t>(inCh)), out(static_cast<size_t>(outCh));
    std::vector<float> mono;
    size_t done = 0;
    while (done < frames) {
        const int n = int(std::min<size_t>(size_t(plan.block), frames - done));
        mono.resize(size_t(n));
        signal->render(mono.data(), n);
        if (!mark.signalOn)
            std::fill(mono.begin(), mono.end(), 0.0f);
        std::vector<const float*> ip;
        std::vector<float*> op;
        for (int c = 0; c < inCh; ++c) {
            in[size_t(c)] = mono;
            ip.push_back(in[size_t(c)].data());
        }
        for (int c = 0; c < outCh; ++c) {
            out[size_t(c)].assign(size_t(n), 0.0f);
            op.push_back(out[size_t(c)].data());
        }
        if (!inst->process(ip.data(), op.data(), n, {})) {
            error = "process failed in the fresh instance";
            return {};
        }
        for (int c = 0; c < outCh; ++c)
            result[size_t(c)].insert(result[size_t(c)].end(), out[size_t(c)].begin(), out[size_t(c)].end());
        done += size_t(n);
    }
    return result;
}

} // namespace seamhost
