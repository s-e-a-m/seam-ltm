// seam-host — host core. See host_core.h.
#include "host_core.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace seamhost {

namespace {
// The host context handed to every plugin (IHostApplication). One per
// process, as in editorhost; PlugProvider reads it from the factory.
HostApplication& hostContext() {
    static HostApplication context;
    return context;
}

std::vector<char> bytes(MemoryStream& s) {
    return std::vector<char>(s.getData(), s.getData() + s.getSize());
}
} // namespace

// ─── PluginModule ──────────────────────────────────────────────────────────

struct PluginModule::Impl {
    VST3::Hosting::Module::Ptr module;
    std::unique_ptr<VST3::Hosting::PluginFactory> factory;
    std::unique_ptr<VST3::Hosting::ClassInfo> classInfo;
    std::string bundle, name, vendor, subCategories;
};

PluginModule::PluginModule() : impl(std::make_unique<Impl>()) {}

PluginModule::~PluginModule() {
    impl->classInfo.reset();
    impl->factory.reset();
    impl->module = nullptr;
}

std::shared_ptr<PluginModule> PluginModule::load(const std::string& bundlePath, std::string& error) {
    PluginContextFactory::instance().setPluginContext(&hostContext());

    std::shared_ptr<PluginModule> m(new PluginModule());
    m->impl->bundle = bundlePath;
    std::string moduleError;
    m->impl->module = VST3::Hosting::Module::create(bundlePath, moduleError);
    if (!m->impl->module) {
        error = "cannot load " + bundlePath + (moduleError.empty() ? "" : ": " + moduleError);
        return nullptr;
    }
    auto factory = m->impl->module->getFactory();
    for (auto& classInfo : factory.classInfos()) {
        if (classInfo.category() != kVstAudioEffectClass)
            continue;
        m->impl->classInfo = std::make_unique<VST3::Hosting::ClassInfo>(classInfo);
        break;
    }
    if (!m->impl->classInfo) {
        error = "no audio effect class in " + bundlePath;
        return nullptr;
    }
    m->impl->factory = std::make_unique<VST3::Hosting::PluginFactory>(factory);
    m->impl->name = m->impl->classInfo->name();
    // The class may name its own vendor; the factory's is the fallback.
    m->impl->vendor = m->impl->classInfo->vendor();
    if (m->impl->vendor.empty())
        m->impl->vendor = factory.info().vendor();
    m->impl->subCategories = m->impl->classInfo->subCategoriesString();
    return m;
}

const std::string& PluginModule::name() const { return impl->name; }
const std::string& PluginModule::vendor() const { return impl->vendor; }
const std::string& PluginModule::subCategories() const { return impl->subCategories; }
bool PluginModule::isGenerator() const {
    return impl->subCategories.find("Generator") != std::string::npos;
}

// ─── Instance ──────────────────────────────────────────────────────────────

struct Instance::Impl {
    std::shared_ptr<PluginModule> module;
    IPtr<PlugProvider> provider;
    IPtr<IComponent> component;
    IPtr<IEditController> controller;
    IPtr<IAudioProcessor> processor;
    bool active = false, processing = false, busesDone = false;
    double rate = 48000.0;
    int32 maxBlock = 512;
    bool playing = true;
    TSamples continuous = 0, project = 0;
    ProcessContext last{};
    std::vector<std::vector<float>> scratchIn, scratchOut;
    std::vector<bool> busIn, busOut;
};

Instance::Instance() : impl(std::make_unique<Impl>()) {}

Instance::~Instance() {
    if (impl->processing && impl->processor)
        impl->processor->setProcessing(false);
    if (impl->active)
        impl->component->setActive(false);
    impl->processor = nullptr;
    impl->component = nullptr;
    // Controller before provider; the module (shared) goes last.
    impl->controller = nullptr;
    impl->provider = nullptr;
    impl->module = nullptr;
}

std::unique_ptr<Instance> PluginModule::create(std::string& error) {
    PluginContextFactory::instance().setPluginContext(&hostContext());
    std::unique_ptr<Instance> i(new Instance());
    i->impl->module = shared_from_this();
    auto provider = owned(new PlugProvider(*impl->factory, *impl->classInfo, true));
    if (!provider->initialize()) {
        error = "cannot start " + impl->name + " in " + impl->bundle;
        return nullptr;
    }
    i->impl->provider = provider;
    // getComponent()/getController() return an extra reference each.
    IComponent* comp = provider->getComponent();
    IEditController* ctrl = provider->getController();
    if (!comp || !ctrl) {
        error = "no component or controller for " + impl->name;
        return nullptr;
    }
    i->impl->component = owned(comp);
    i->impl->controller = owned(ctrl);
    FUnknownPtr<IAudioProcessor> proc(comp);
    if (!proc) {
        error = impl->name + " is not an audio processor";
        return nullptr;
    }
    i->impl->processor = proc;
    return i;
}

const std::string& Instance::name() const { return impl->module->name(); }
IEditController* Instance::controller() const { return impl->controller.get(); }

namespace {
std::vector<BusInfo> buses(IComponent& comp, IAudioProcessor& proc, BusDirection dir) {
    std::vector<BusInfo> out;
    const int32 n = comp.getBusCount(kAudio, dir);
    for (int32 b = 0; b < n; ++b) {
        Vst::BusInfo info{};
        if (comp.getBusInfo(kAudio, dir, b, info) != kResultOk)
            continue;
        seamhost::BusInfo bi;
        bi.name = VST3::StringConvert::convert(info.name);
        bi.channels = info.channelCount;
        proc.getBusArrangement(dir, b, bi.arrangement);
        out.push_back(bi);
    }
    return out;
}
} // namespace

std::vector<BusInfo> Instance::inputs() const { return buses(*impl->component, *impl->processor, kInput); }
std::vector<BusInfo> Instance::outputs() const { return buses(*impl->component, *impl->processor, kOutput); }

std::vector<ParamInfo> Instance::params() const {
    std::vector<ParamInfo> out;
    const int32 n = impl->controller->getParameterCount();
    for (int32 k = 0; k < n; ++k) {
        ParameterInfo info{};
        if (impl->controller->getParameterInfo(k, info) != kResultOk)
            continue;
        ParamInfo p;
        p.id = info.id;
        p.title = VST3::StringConvert::convert(info.title);
        p.units = VST3::StringConvert::convert(info.units);
        p.stepCount = info.stepCount;
        p.defaultNorm = info.defaultNormalizedValue;
        p.flags = info.flags;
        out.push_back(p);
    }
    return out;
}

bool Instance::setup(double rate, int32 maxBlock) {
    if (impl->active)
        return false;
    ProcessSetup setup{kRealtime, kSample32, maxBlock, rate};
    if (impl->processor->setupProcessing(setup) != kResultOk)
        return false;
    // The same instant, counted at the new rate.
    if (rate != impl->rate) {
        impl->continuous = TSamples(std::llround(double(impl->continuous) * rate / impl->rate));
        impl->project = TSamples(std::llround(double(impl->project) * rate / impl->rate));
    }
    impl->rate = rate;
    impl->maxBlock = maxBlock;
    if (!impl->busesDone) {
        if (impl->component->getBusCount(kAudio, kInput) > 0)
            impl->component->activateBus(kAudio, kInput, 0, true);
        if (impl->component->getBusCount(kAudio, kOutput) > 0)
            impl->component->activateBus(kAudio, kOutput, 0, true);
        impl->busesDone = true;
    }
    return true;
}

bool Instance::setActive(bool on) {
    if (on == impl->active)
        return true;
    if (!on && impl->processing)
        setProcessing(false);
    if (impl->component->setActive(on) != kResultOk)
        return false;
    impl->active = on;
    return true;
}

bool Instance::setProcessing(bool on) {
    if (on == impl->processing)
        return true;
    // Many plugins return kNotImplemented: the call is still made, as a DAW
    // makes it, and processing is considered on.
    const tresult r = impl->processor->setProcessing(on);
    if (r != kResultOk && r != kNotImplemented)
        return false;
    impl->processing = on;
    return true;
}

bool Instance::activateBus(bool input, int index, bool on) {
    const BusDirection dir = input ? kInput : kOutput;
    if (index < 0 || index >= impl->component->getBusCount(kAudio, dir))
        return false;
    if (impl->component->activateBus(kAudio, dir, index, on) != kResultOk)
        return false;
    // The component does not report a bus's state back: the host keeps it.
    auto& v = input ? impl->busIn : impl->busOut;
    if (int(v.size()) <= index)
        v.resize(index + 1, true);
    v[index] = on;
    return true;
}

bool Instance::busActive(bool input, int index) const {
    auto& v = input ? impl->busIn : impl->busOut;
    return index >= int(v.size()) ? true : bool(v[index]);
}

void Instance::setTransport(bool playing) { impl->playing = playing; }
void Instance::setPosition(TSamples samples) { impl->continuous = impl->project = samples; }
TSamples Instance::position() const { return impl->continuous; }
const ProcessContext& Instance::lastContext() const { return impl->last; }

bool Instance::process(const float* const* in, float* const* out, int32 frames,
                       const ParamChanges& changesAtStart) {
    if (frames <= 0 || frames > impl->maxBlock)
        return false;
    const auto ins = inputs();
    const auto outs = outputs();

    // One AudioBusBuffers per bus, as the SDK requires; only bus 0 carries
    // the caller's audio. Other buses get zeroed scratch buffers.
    std::vector<AudioBusBuffers> inBufs(ins.size()), outBufs(outs.size());
    std::vector<std::vector<float*>> inPtrs(ins.size()), outPtrs(outs.size());
    impl->scratchIn.clear();
    impl->scratchOut.clear();
    auto scratch = [&](std::vector<std::vector<float>>& pool) {
        pool.emplace_back(size_t(frames), 0.0f);
        return pool.back().data();
    };
    impl->scratchIn.reserve(64);
    impl->scratchOut.reserve(64);
    for (size_t b = 0; b < ins.size(); ++b) {
        for (int c = 0; c < ins[b].channels; ++c)
            inPtrs[b].push_back(b == 0 && in ? const_cast<float*>(in[c]) : scratch(impl->scratchIn));
        inBufs[b].numChannels = ins[b].channels;
        inBufs[b].channelBuffers32 = inPtrs[b].data();
    }
    for (size_t b = 0; b < outs.size(); ++b) {
        for (int c = 0; c < outs[b].channels; ++c)
            outPtrs[b].push_back(b == 0 ? out[c] : scratch(impl->scratchOut));
        outBufs[b].numChannels = outs[b].channels;
        outBufs[b].channelBuffers32 = outPtrs[b].data();
    }

    ParameterChanges changes(int32(changesAtStart.size()));
    for (auto& [id, value] : changesAtStart) {
        int32 qi = 0, pi = 0;
        if (auto* q = changes.addParameterData(id, qi))
            q->addPoint(0, value, pi);
        impl->controller->setParamNormalized(id, value);
    }

    ProcessContext ctx{};
    ctx.state = ProcessContext::kContTimeValid | ProcessContext::kTempoValid |
                ProcessContext::kProjectTimeMusicValid | ProcessContext::kTimeSigValid |
                (impl->playing ? ProcessContext::kPlaying : 0);
    ctx.sampleRate = impl->rate;
    ctx.projectTimeSamples = impl->project;
    ctx.continousTimeSamples = impl->continuous;
    ctx.tempo = 120.0;
    ctx.timeSigNumerator = 4;
    ctx.timeSigDenominator = 4;
    ctx.projectTimeMusic = double(impl->project) / impl->rate * 2.0; // quarters at 120 BPM

    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = frames;
    data.numInputs = int32(inBufs.size());
    data.numOutputs = int32(outBufs.size());
    data.inputs = inBufs.empty() ? nullptr : inBufs.data();
    data.outputs = outBufs.empty() ? nullptr : outBufs.data();
    data.inputParameterChanges = &changes;
    data.processContext = &ctx;

    impl->last = ctx;
    const tresult r = impl->processor->process(data);
    impl->continuous += frames;
    if (impl->playing)
        impl->project += frames;
    if (!outs.empty() && !busActive(false, 0))
        for (int c = 0; c < outs[0].channels; ++c)
            std::fill(out[c], out[c] + frames, 0.0f);
    return r == kResultOk;
}

bool Instance::getState(std::vector<char>& component, std::vector<char>& controller) {
    MemoryStream cs, es;
    if (impl->component->getState(&cs) != kResultOk)
        return false;
    component = bytes(cs);
    // A controller with no state of its own may answer kNotImplemented.
    const tresult r = impl->controller->getState(&es);
    if (r != kResultOk && r != kNotImplemented)
        return false;
    controller = bytes(es);
    return true;
}

bool Instance::setState(const std::vector<char>& component, const std::vector<char>& controller) {
    // A host loads the component, then hands the same bytes to the
    // controller (setComponentState), then the controller's own state.
    {
        MemoryStream s;
        int32 written = 0;
        s.write(const_cast<char*>(component.data()), int32(component.size()), &written);
        s.seek(0, IBStream::kIBSeekSet, nullptr);
        if (impl->component->setState(&s) != kResultOk)
            return false;
        s.seek(0, IBStream::kIBSeekSet, nullptr);
        const tresult r = impl->controller->setComponentState(&s);
        if (r != kResultOk && r != kNotImplemented)
            return false;
    }
    if (!controller.empty()) {
        MemoryStream s;
        int32 written = 0;
        s.write(const_cast<char*>(controller.data()), int32(controller.size()), &written);
        s.seek(0, IBStream::kIBSeekSet, nullptr);
        const tresult r = impl->controller->setState(&s);
        if (r != kResultOk && r != kNotImplemented)
            return false;
    }
    return true;
}

uint32 Instance::latency() const { return impl->processor->getLatencySamples(); }
uint32 Instance::tail() const { return impl->processor->getTailSamples(); }
double Instance::rate() const { return impl->rate; }

} // namespace seamhost
