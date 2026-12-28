// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
//
// Exercise the actual VST3 wrapper. This offline host never opens an audio
// device, editor, controller, or a plug-in from an installation search path.
#if defined (_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
 #include <objbase.h>
#elif defined (__APPLE__)
 #include <CoreFoundation/CoreFoundation.h>
#else
 #include <dlfcn.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;

void require (bool ok, const char* reason)
{
    if (! ok)
        throw std::runtime_error (reason);
}

// The host owns these interfaces until the last process call returns.
template <class Interface>
struct HostObject : Interface
{
    explicit HostObject (const TUID& id) : type (id) {}
    const TUID& type;
    std::atomic<uint32> references { 1 };

    tresult PLUGIN_API queryInterface (const TUID iid, void** result) override
    {
        if (result == nullptr)
            return kInvalidArgument;
        *result = nullptr;
        if (! FUnknownPrivate::iidEqual (iid, type) && ! FUnknownPrivate::iidEqual (iid, FUnknown_iid))
            return kNoInterface;
        *result = static_cast<Interface*> (this);
        addRef();
        return kResultOk;
    }

    uint32 PLUGIN_API addRef() override  { return ++references; }
    uint32 PLUGIN_API release() override { return --references; }
};

struct Host final : HostObject<IHostApplication>
{
    Host() : HostObject (IHostApplication_iid) {}

    tresult PLUGIN_API getName (String128 name) override
    {
        constexpr auto text = u"LiveTrack offline QA";
        std::copy_n (text, std::char_traits<char16_t>::length (text) + 1, name);
        return kResultOk;
    }

    tresult PLUGIN_API createInstance (TUID, TUID, void** result) override
    {
        if (result != nullptr)
            *result = nullptr;
        return kNoInterface;
    }
};

// Use the published automation IDs even when no editor/controller exists.
// JUCE's VST3 mapping hashes the ASCII parameter ID and clears the sign bit.
constexpr ParamID parameter (const char* name)
{
    ParamID result = 0;
    while (*name != '\0')
        result = 31u * result + static_cast<unsigned char> (*name++);
    return result & 0x7fffffffu;
}

// Read-only input automation. Each point is applied at sample zero of the
// first block. A restart after changing a model must also reset DSP history.
struct Point final : HostObject<IParamValueQueue>
{
    Point() : HostObject (IParamValueQueue_iid) {}
    ParamID id = 0;
    ParamValue value = 0.0;

    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return 1; }
    tresult PLUGIN_API getPoint (int32 index, int32& offset, ParamValue& result) override
    {
        if (index != 0)
            return kInvalidArgument;
        offset = 0;
        result = value;
        return kResultOk;
    }
    tresult PLUGIN_API addPoint (int32, ParamValue, int32&) override { return kNotImplemented; }
};

struct Changes final : HostObject<IParameterChanges>
{
    Changes() : HostObject (IParameterChanges_iid) {}
    Point points[6];
    int32 count = 0;

    void set (ParamID id, ParamValue value)
    {
        require (count < static_cast<int32> (std::size (points)), "too many parameters for test");
        auto& p = points[count++];
        p.id = id;
        p.value = value;
    }

    int32 PLUGIN_API getParameterCount() override { return count; }
    IParamValueQueue* PLUGIN_API getParameterData (int32 i) override
    {
        return i >= 0 && i < count ? &points[i] : nullptr;
    }
    IParamValueQueue* PLUGIN_API addParameterData (const ParamID&, int32&) override { return nullptr; }
};

struct Module
{
    using Factory = IPluginFactory* (PLUGIN_API*)();
    using Exit = bool (*)();
    Exit exitModule = nullptr;
    IPluginFactory* factory = nullptr;
    PClassInfo effect {};

   #if defined (_WIN32)
    using Path = const wchar_t*;
    HMODULE handle = nullptr;
    HRESULT com = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);
   #elif defined (__APPLE__)
    using Path = const char*;
    CFBundleRef handle = nullptr;
   #else
    using Path = const char*;
    void* handle = nullptr;
   #endif

    ~Module()
    {
        if (factory) factory->release();
        if (exitModule) exitModule();
       #if defined (_WIN32)
        if (handle) FreeLibrary (handle);
        if (SUCCEEDED (com)) CoUninitialize();
       #elif defined (__APPLE__)
        if (handle)
        {
            CFBundleUnloadExecutable (handle);
            CFRelease (handle);
        }
       #else
        if (handle) dlclose (handle);
       #endif
    }

    void open (Path path)
    {
       #if defined (_WIN32)
        require (SUCCEEDED (com), "CoInitializeEx");
        handle = LoadLibraryExW (path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        require (handle != nullptr, "LoadLibraryExW");
        auto init = reinterpret_cast<bool (*)()> (GetProcAddress (handle, "InitDll"));
        auto get = reinterpret_cast<Factory> (GetProcAddress (handle, "GetPluginFactory"));
        require (init && init(), "InitDll");
        exitModule = reinterpret_cast<Exit> (GetProcAddress (handle, "ExitDll"));
       #elif defined (__APPLE__)
        auto url = CFURLCreateFromFileSystemRepresentation (nullptr, reinterpret_cast<const UInt8*> (path),
                                                            std::strlen (path), true);
        require (url != nullptr, "CFURLCreateFromFileSystemRepresentation");
        handle = CFBundleCreate (nullptr, url);
        CFRelease (url);
        require (handle && CFBundleLoadExecutable (handle), "CFBundleLoadExecutable");
        auto symbol = [this] (CFStringRef key) { return CFBundleGetFunctionPointerForName (handle, key); };
        auto init = reinterpret_cast<bool (*) (CFBundleRef)> (symbol (CFSTR ("bundleEntry")));
        auto get = reinterpret_cast<Factory> (symbol (CFSTR ("GetPluginFactory")));
        require (init && init (handle), "bundleEntry");
        exitModule = reinterpret_cast<Exit> (symbol (CFSTR ("bundleExit")));
       #else
        handle = dlopen (path, RTLD_LOCAL | RTLD_NOW);
        if (! handle)
            throw std::runtime_error (dlerror());
        auto init = reinterpret_cast<bool (*) (void*)> (dlsym (handle, "ModuleEntry"));
        auto get = reinterpret_cast<Factory> (dlsym (handle, "GetPluginFactory"));
        require (init && init (handle), "ModuleEntry");
        exitModule = reinterpret_cast<Exit> (dlsym (handle, "ModuleExit"));
       #endif

        require (exitModule && get && (factory = get()), "VST3 module exports");
        int found = 0;
        for (int i = 0; i < factory->countClasses(); ++i)
        {
            PClassInfo entry {};
            require (factory->getClassInfo (i, &entry) == kResultOk, "getClassInfo");
            if (std::strcmp (entry.category, kVstAudioEffectClass) == 0)
            {
                ++found;
                effect = entry;
            }
        }
        require (found == 1, "expected a single audio effect");
    }
};

constexpr int block = 1024;

struct Instance
{
    Host host;
    IComponent* component = nullptr;
    IAudioProcessor* audio = nullptr;
    bool initialized = false, active = false, processing = false;
    ProcessSetup setup {};
    int channels = 0;

    ~Instance()
    {
        if (processing) audio->setProcessing (false);
        if (active) component->setActive (false);
        if (audio) audio->release();
        if (initialized) component->terminate();
        if (component) component->release();
    }

    void open (Module& module, int rate, int channelCount)
    {
        channels = channelCount;
        auto** result = reinterpret_cast<void**> (&component);
        require (module.factory->createInstance (module.effect.cid, IComponent_iid, result) == kResultOk
                 && component, "createInstance");
        require (component->initialize (&host) == kResultOk, "initialize");
        initialized = true;
        require (component->queryInterface (IAudioProcessor_iid, reinterpret_cast<void**> (&audio)) == kResultOk
                 && audio, "IAudioProcessor");
        const auto layout = channels == 1 ? SpeakerArr::kMono : SpeakerArr::kStereo;
        SpeakerArrangement input = layout, output = layout;
        require (audio->setBusArrangements (&input, 1, &output, 1) == kResultOk, "setBusArrangements");
        for (auto dir : { kInput, kOutput })
        {
            SpeakerArrangement actual = 0;
            require (component->getBusCount (kAudio, dir) == 1
                     && audio->getBusArrangement (dir, 0, actual) == kResultOk
                     && actual == layout, "unexpected bus layout");
            require (component->activateBus (kAudio, dir, 0, true) == kResultOk, "activateBus");
        }
        setup = { kRealtime, kSample32, block, static_cast<double> (rate) };
        prepare();
        activate (true);
        process (true);
    }

    void prepare()
    {
        require (audio->setupProcessing (setup) == kResultOk, "setupProcessing");
    }

    void activate (bool on)
    {
        require (component->setActive (on) == kResultOk, "setActive");
        active = on;
    }

    void process (bool on)
    {
        require (audio->setProcessing (on) == kResultOk, "setProcessing");
        processing = on;
    }

    void restart (int mode)
    {
        // Mode 0 is essential. A host can restart without a new prepareToPlay.
        process (false);
        if (mode > 0)
        {
            activate (false);
            if (mode == 2)
                prepare();
            activate (true);
        }
        process (true);
    }

    std::vector<float> signal (int samples, int seed) const
    {
        std::vector<float> source (samples * channels);
        if (seed != 0)
        {
            // Deterministic voiced pulse train, broadband hiss and isolated spikes.
            unsigned state = static_cast<unsigned> (seed);
            for (int i = 0; i < samples; ++i)
                for (int c = 0; c < channels; ++c)
                {
                    state = state * 1664525u + 1013904223u;
                    const double phase = 6.283185307179586 * (143 + seed * 9 + c * 37) * i / setup.sampleRate;
                    const double hiss = 0.018 * (static_cast<double> (state >> 16) / 32768.0 - 1.0);
                    source[c * samples + i] = static_cast<float> (hiss + (i % 3727 == 0 ? 0.18 : 0.0)
                        + 0.14 * std::sin (phase) + 0.09 * std::sin (phase * 2.0) + 0.05 * std::sin (phase * 5.0));
                }
        }

        return source;
    }

    std::vector<float> render (int samples, int seed, bool inPlace)
    {
        return run (signal (samples, seed), inPlace);
    }

    std::vector<float> run (std::vector<float> source, bool inPlace, Changes* changes = nullptr)
    {
        const int samples = static_cast<int> (source.size()) / channels;
        require (samples > 0 && samples * channels == static_cast<int> (source.size()), "invalid input");
        std::vector<float> target (source.size(), std::numeric_limits<float>::quiet_NaN());
        AudioBusBuffers input, output;
        float* in[2] {};
        float* out[2] {};
        input.numChannels = output.numChannels = channels;
        input.channelBuffers32 = in;
        output.channelBuffers32 = out;
        ProcessData data;
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numInputs = data.numOutputs = 1;
        data.inputs = &input;
        data.outputs = &output;

        int offset = 0, index = 0;
        while (offset < samples)
        {
            constexpr int sizes[] { 1, 31, 127, 512, 257, 13, 480, block, 63 };
            data.numSamples = std::min (samples - offset, sizes[index++ % std::size (sizes)]);
            input.silenceFlags = output.silenceFlags = 0;
            for (int c = 0; c < channels; ++c)
            {
                in[c] = source.data() + c * samples + offset;
                out[c] = inPlace ? in[c] : target.data() + c * samples + offset;
            }
            data.inputParameterChanges = offset == 0 ? changes : nullptr;
            require (audio->process (data) == kResultOk, "process");
            offset += data.numSamples;
        }
        if (inPlace)
            source.swap (target);
        for (float sample : target)
            require (std::isfinite (sample), "non-finite or unwritten output");
        return target;
    }
};

void checkModel (Instance& instance, const std::vector<float>& factory, int samples)
{
    // The enabled factory model must differ from Original. Return to it
    // through automation and compare all samples with the untouched factory.
    Changes original, trained;
    original.set (parameter ("model"), 0.0);
    trained.set (parameter ("model"), 1.0);

    instance.restart (0);
    const auto stock = instance.run (instance.signal (samples, 1), true, &original);
    require (stock != factory, "model switch had no effect");
    instance.restart (0);
    const auto restored = instance.run (instance.signal (samples, 1), false, &trained);
    require (restored == factory, "factory model did not return after Original");
}

// Split the same input at fixed sample positions, once inside the startup
// mute and once after it. An explicit Bypass overrides the audible mute.
// Disabling it must reveal the same in-flight signal as continuous processing.
void checkBypass (Instance& instance, const std::vector<float>& factory, int samples)
{
    const int rate = static_cast<int> (instance.setup.sampleRate);
    const auto input = instance.signal (samples, 1);
    for (const int split : { rate / 200, rate / 6 })
        for (const bool inPlace : { false, true })
        {
            std::vector<float> first, last;
            for (int ch = 0; ch < instance.channels; ++ch)
            {
                const auto begin = input.begin() + ch * samples;
                first.insert (first.end(), begin, begin + split);
                last.insert (last.end(), begin + split, begin + samples);
            }

            Changes bypass, enable;
            bypass.set (parameter ("bypass"), 1.0);
            enable.set (parameter ("bypass"), 0.0);
            instance.restart (0);
            const auto dry = instance.run (first, inPlace, &bypass);
            require (dry == first, "explicit Bypass failed to preserve the input");
            const auto wet = instance.run (last, inPlace, &enable);
            for (int ch = 0; ch < instance.channels; ++ch)
            {
                const auto begin = wet.begin() + ch * (samples - split);
                require (std::equal (begin, begin + (samples - split), factory.begin() + ch * samples + split),
                         "disabling Bypass changed the running model or startup envelope");
            }
        }
}

// Restore Lookahead or the gate one block after sound starts. Check against
// the same automated signal with Startup off so the latency change itself
// is present in both takes. Neither render relies on host delay compensation.
void checkStartupAutomation (Module& module, int rate, int latency)
{
    Instance instance;
    instance.open (module, rate, 1);
    for (bool wait : { false, true })
    {
        const int prefix = wait ? rate / 4 + 13 : 0;
        const int cut = prefix + rate / 100 + 3;
        auto input = instance.signal (rate / 3, 5);
        input.insert (input.begin(), prefix, 0.0f);
        for (bool changeGate : { false, true })
            for (bool increase : { false, true })
                for (bool quiet : { false, true })
                {
                    auto render = [&] (double startup)
                    {
                        Changes initial, next;
                        initial.set (parameter ("startup"), startup);
                        initial.set (parameter ("startupOnSignal"), wait ? 1.0 : 0.0);
                        initial.set (parameter ("vadGate"), (! changeGate || ! increase) ? 1.0 : 0.0);
                        initial.set (parameter ("vadRetroactiveGracePeriod"), (changeGate || ! increase) ? 1.0 : 0.0);
                        next.set (parameter (changeGate ? "vadGate" : "vadRetroactiveGracePeriod"),
                                  increase ? 1.0 : 0.0);
                        instance.restart (0);
                        auto result = instance.run ({ input.begin(), input.begin() + cut }, true, &initial);
                        const auto tail = instance.run ({ input.begin() + cut, input.end() }, false, &next);
                        result.insert (result.end(), tail.begin(), tail.end());
                        return result;
                    };
                    const auto reference = render (0.0);
                    const auto actual = render (quiet ? 1.0 : 0.5);
                    const int open = prefix + latency + (increase ? rate / 10 : 0) + (quiet ? rate / 10 : 0);
                    const int full = open + (quiet ? rate / 50 : static_cast<int> (std::lround (rate * 0.001)));
                    require (std::all_of (actual.begin(), actual.begin() + open, [] (float x) { return x == 0.0f; }),
                             "startup opened too soon after a latency change");
                    require (std::any_of (reference.begin() + full, reference.begin() + full + rate / 20,
                                          [] (float x) { return std::abs (x) > 0.001f; }),
                             "no signal to verify the end of startup");
                    require (std::equal (actual.begin() + full, actual.end(), reference.begin() + full),
                             "startup stayed muted after the new latency and fade");
                }
    }
}

// Shrinking the lookahead cannot retract samples already rendered.
// At 48 kHz this switch occurs 130 samples into a 480-sample output
// frame. The new nominal deadline has passed, but 350 samples from
// the previous delay are still waiting for the host.
void checkOutputDrain (Module& module)
{
    Instance instance;
    instance.open (module, 48000, 1);
    const auto input = instance.signal (12000, 5);
    constexpr int cut = 6370, drained = 6720, full = drained + 960;
    auto render = [&] (double startup)
    {
        Changes first, second;
        first.set (parameter ("startup"), startup);
        first.set (parameter ("vadRetroactiveGracePeriod"), 1.0);
        second.set (parameter ("vadRetroactiveGracePeriod"), 0.0);
        instance.restart (0);
        auto result = instance.run ({ input.begin(), input.begin() + cut }, false, &first);
        const auto tail = instance.run ({ input.begin() + cut, input.end() }, true, &second);
        result.insert (result.end(), tail.begin(), tail.end());
        return result;
    };
    const auto reference = render (0.0);
    const auto quiet = render (1.0);
    require (std::any_of (reference.begin() + cut, reference.begin() + drained,
                          [] (float v) { return std::abs (v) > 0.001f; }),
             "no buffered output in the drain test");
    require (std::all_of (quiet.begin(), quiet.begin() + drained, [] (float v) { return v == 0.0f; }),
             "old buffered audio escaped on lookahead reduction");
    require (std::equal (quiet.begin() + full, quiet.end(), reference.begin() + full),
             "late lookahead reduction muted the new audio");
}

void checkRouting (Module& module, int rate, int latency)
{
    Instance mono, stereo;
    mono.open (module, rate, 1);
    stereo.open (module, rate, 2);

    // The host supplies a long silent pre-roll. The first tiny samples
    // precede activity detection, and the source changes sides after reset.
    auto mic = mono.signal (rate / 3 + 13, 7);
    mic[0] = 1.7e-7f;
    mic[1] = -6.4e-6f;
    mic[2] = 1.0e-5f;
    const int prefix = rate / 4 + 37;
    mic.insert (mic.begin(), prefix, 0.0f);
    const int length = static_cast<int> (mic.size());

    for (bool inPlace : { false, true })
    {
        Changes off;
        off.set (parameter ("startup"), 0.0);
        mono.restart (0);
        const auto reference = mono.run (mic, inPlace, &off);
        const auto onset = reference.begin() + prefix + latency;
        require (std::any_of (onset, onset + rate / 10, [] (float v) { return std::abs (v) > 0.001f; }),
                 "no signal in the interval that Quiet should mute");

        for (bool wait : { true, false })
            for (bool quiet : { true, false })
            {
                Changes controls;
                controls.set (parameter ("startup"), quiet ? 1.0 : 0.5);
                controls.set (parameter ("startupOnSignal"), wait ? 1.0 : 0.0);
                mono.restart (0);
                const auto expected = mono.run (mic, inPlace, &controls);

                if (wait)
                {
                    const auto stop = prefix + latency + (quiet ? rate / 10 : 0);
                    const auto full = stop + (quiet ? rate / 50 : static_cast<int> (std::lround (rate * 0.001)));
                    require (std::all_of (expected.begin(), expected.begin() + stop, [] (float v) { return v == 0.0f; }),
                             "On signal failed to wait through pre-roll and startup");
                    require (std::equal (expected.begin() + full, expected.end(), reference.begin() + full),
                             "On signal changed the signal after its fade");
                }
                else
                {
                    require (expected == reference, "unexpected startup after silent pre-roll");
                }

                controls.set (parameter ("channelMode"), 1.0);
                controls.set (parameter ("monoSource"), 1.0 / 3.0);
                for (int side : { 0, 1 })
                {
                    std::vector<float> oneSided (2 * length);
                    std::copy (mic.begin(), mic.end(), oneSided.begin() + side * length);
                    stereo.restart (0);
                    const auto both = stereo.run (oneSided, inPlace, &controls);
                    for (int c : { 0, 1 })
                        require (std::equal (expected.begin(), expected.end(), both.begin() + c * length),
                                 "Auto L/R differs from the true mono input");
                }
            }
    }
}

// A host may start processing silence before applying channel and startup
// automation. Compare against the same preset present at sample zero.
// In the one-sided cases the first active block also restores the routing.
void checkAutoLevel (Module& module, int rate)
{
    const float floor[] { 0.0000316f, 0.0001259f, 0.0005623f };
    Instance instance;
    instance.open (module, rate, 2);
    const int length = rate / 2 + 47;
    auto mic = instance.signal (length, 3);
    for (int i = 0; i < length; i += rate / 100)
        mic[i] = 0.04f; // Both the initial and every subsequent hold include a clear microphone peak.

    for (bool inPlace : { false, true })
        for (int k = 1; k <= 3; ++k)
        {
            auto render = [&] (int level, bool right, bool automatic, bool delayed) {
                std::vector<float> source (length * 2);
                auto live = source.begin() + (right ? length : 0);
                auto spare = source.begin() + (right ? 0 : length);
                for (int i = 0; i < length; ++i)
                {
                    live[i] = (delayed && i < 2017) ? 0.0f : mic[i];
                    spare[i] = (i % 9 < 5 ? 1.0f : -1.0f) * floor[k - 1];
                }
                instance.restart (0);
                Changes controls;
                controls.set (parameter ("channelMode"), 1.0);
                controls.set (parameter ("monoSource"), automatic ? 1.0 / 3.0 : (right ? 1.0 : 2.0 / 3.0));
                controls.set (parameter ("autoLevel"), level / 3.0);
                const auto result = instance.run (source, inPlace, &controls);
                require (std::equal (result.begin(), result.begin() + length, result.begin() + length),
                         "Auto Level did not produce matching mono outputs");
                return result;
            };
            const auto expected = render (0, false, false, false);
            require (render (k, false, true, false) == expected && render (k, true, true, false) == expected,
                     "unused input changed the signal above the configured sensitivity");
            require (render (k - 1, true, true, false) != expected, "lower detector setting ignored the second input");
            require (render (k - 1, true, true, true) == render (k - 1, false, true, true),
                     "swapping the active input changed the Auto L/R transition");
        }
}

void checkStartupLevel (Module& module, int rate, int latency)
{
    // Peaks just inside each selectable limit but above the preceding
    // one. Mix 97% keeps a tiny reference even on a fully closed band.
    const float noise[] { 0.0000316f, 0.0001259f, 0.0003548f };
    Instance instance;
    instance.open (module, rate, 2);
    const int lead = rate / 4 + 17, tail = rate / 3, length = lead + tail;
    for (bool inPlace : { false, true })
        for (bool right : { false, true })
            for (bool quiet : { false, true })
                for (int level = 1; level <= 3; ++level)
                {
                    std::vector<float> source (2 * length);
                    auto channel = source.begin() + (right ? length : 0);
                    for (int i = 0; i < lead; ++i)
                        channel[i] = ((i / 7) % 2 ? -1.0f : 1.0f) * noise[level - 1];
                    auto mic = instance.signal (tail, 3);
                    std::copy_n (mic.begin(), tail, channel + lead);
                    channel[lead] = right ? -0.04f : 0.04f;
                    auto render = [&] (double startupMode, int trigger)
                    {
                        instance.restart (0);
                        Changes initial;
                        initial.set (parameter ("channelMode"), 1.0);
                        initial.set (parameter ("monoSource"), 1.0 / 3.0);
                        initial.set (parameter ("mix"), 0.97);
                        initial.set (parameter ("startup"), startupMode);
                        initial.set (parameter ("startupOnSignal"), 1.0);
                        initial.set (parameter ("startupLevel"), trigger / 3.0);
                        return instance.run (source, inPlace, &initial);
                    };
                    const double mode = quiet ? 1.0 : 0.5;
                    const auto reference = render (0.0, 0);
                    const auto first = render (mode, level - 1);
                    const auto gated = render (mode, level);
                    const int hold = lead + latency + (quiet ? rate / 10 : 0);
                    const int fade = static_cast<int> (std::lround (rate * (quiet ? 0.020 : 0.001)));
                    require (std::equal (gated.begin(), gated.begin() + length, gated.begin() + length),
                             "startup level changed the mono image");
                    require (std::any_of (first.begin() + lead - 1024, first.begin() + lead,
                                          [] (float v) { return v != 0.0f; }),
                             "lower startup level did not pass the lead-in");
                    require (std::equal (first.begin() + lead, first.begin() + length, reference.begin() + lead),
                             "lower startup level opened late");
                    require (std::all_of (gated.begin(), gated.begin() + hold, [] (float v) { return v == 0.0f; }),
                             "background signal opened the startup mute");
                    for (int i = 0; i < fade; ++i)
                    {
                        const float t = static_cast<float> (i) / fade;
                        const float expected = reference[hold + i] * (t * t * (3.0f - 2.0f * t));
                        require (std::abs (gated[hold + i] - expected) < 1.0e-6f, "startup level fade timing");
                    }
                    const auto open = gated.begin() + hold + fade;
                    require (std::equal (open, gated.begin() + length, reference.begin() + hold + fade),
                             "startup level changed later samples");
                    require (std::any_of (open, gated.begin() + length, [] (float v) { return std::abs (v) > 0.001f; }),
                             "no output after the startup level fade");
                }
}

void checkLatePreset (Module& module, int rate, int latency)
{
    Instance instance;
    instance.open (module, rate, 2);
    const int length = rate / 3;
    for (bool inPlace : { false, true })
        for (bool right : { false, true })
            for (bool quiet : { false, true })
                for (bool restoreRoute : { false, true })
                {
                    auto mic = instance.signal (length, 5);
                    std::fill_n (mic.begin() + (right ? 0 : length), length, 0.0f);
                    mic[right ? length : 0] = 0.04f;

                    auto render = [&] (bool late)
                    {
                        instance.restart (0);
                        Changes initial, restored;
                        const double mode = quiet ? 1.0 : 0.5;
                        initial.set (parameter ("startup"), late && ! restoreRoute ? 0.5 : mode);
                        initial.set (parameter ("startupOnSignal"), late && ! restoreRoute ? 0.0 : 1.0);
                        initial.set (parameter ("channelMode"), late && restoreRoute ? 0.0 : 1.0);
                        initial.set (parameter ("monoSource"), late && restoreRoute ? 0.0 : 1.0 / 3.0);
                        restored.set (parameter ("startup"), mode);
                        restored.set (parameter ("startupOnSignal"), 1.0);
                        restored.set (parameter ("channelMode"), 1.0);
                        restored.set (parameter ("monoSource"), 1.0 / 3.0);

                        const std::vector<float> empty (2 * (rate / 4 + 17));
                        require (instance.run (empty, inPlace, &initial) == empty, "nonzero preset pre-roll");
                        return instance.run (mic, inPlace, &restored);
                    };

                    const auto reference = render (false);
                    const auto end = reference.begin() + length;
                    const auto first = reference.begin() + latency + (quiet ? rate / 10 : 0);
                    require (std::all_of (reference.begin(), first, [] (float v) { return v == 0.0f; }),
                             "early audio in preset reference");
                    require (std::any_of (first, end, [] (float v) { return std::abs (v) > 0.001f; }),
                             "late preset reference missing audio");
                    require (std::equal (reference.begin(), end, end), "preset reference not mono");
                    require (render (true) == reference, "late preset changed the first signal");
                }
}

void check (Module& module, int rate, int channels, uint32 latency)
{
    std::printf ("%d Hz, %d channel(s), expected delay %u\n", rate, channels, latency);
    Instance instance;
    instance.open (module, rate, channels);
    require (instance.audio->getLatencySamples() == latency, "factory latency");
    const int samples = rate / 3 + 19;
    const auto cold = instance.render (samples, 1, false);
    for (int c = 0; c < channels; ++c)
    {
        auto first = cold.begin() + c * samples;
        require (std::all_of (first, first + latency, [] (float v) { return v == 0.0f; }),
                 "output before the reported startup latency");
        require (std::any_of (first + latency, first + samples, [] (float v) { return std::abs (v) > 0.001f; }),
                 "no useful signal after startup");
    }

    for (int mode : { 0, 1, 2 })
        for (bool inPlace : { false, true })
        {
            std::printf ("  restart mode %d, %s\n", mode, inPlace ? "in place" : "out of place");
            // Interrupt active output mid-frame. Zero-valued buffers are sent
            // without the silence flag so the host cannot short-circuit the DSP.
            const int dirty = rate / 4 + 137 + 53 * mode;
            instance.render (dirty, 2, inPlace);
            instance.restart (mode);
            const auto silence = instance.render (samples, 0, inPlace);
            require (std::all_of (silence.begin(), silence.end(), [] (float v) { return v == 0.0f; }),
                     "previous audio leaked into silent input after restart");

            instance.render (dirty + 11, 3, inPlace);
            instance.restart (mode);
            const auto repeat = instance.render (samples, 1, inPlace);
            require (repeat == cold, "restarted audio differs from a clean start");
            require (instance.audio->getLatencySamples() == latency, "latency changed on restart");
        }

    checkModel (instance, cold, samples);
    checkBypass (instance, cold, samples);
}
} // namespace

#if defined (_WIN32)
int wmain (int argc, wchar_t** argv)
#else
int main (int argc, char** argv)
#endif
{
    try
    {
        require (argc == 2, "pass the absolute path to the built VST3 module");
        Module module;
        module.open (argv[1]);
        for (int channels : { 1, 2 })
        {
            check (module, 48000, channels, 1440);
            check (module, 44100, channels, 1478);
            check (module, 96000, channels, 3104);
        }
        checkRouting (module, 48000, 1440);
        checkRouting (module, 44100, 1478);
        checkRouting (module, 96000, 3104);
        checkStartupAutomation (module, 48000, 1440);
        checkStartupAutomation (module, 44100, 1478);
        checkStartupAutomation (module, 96000, 3104);
        checkOutputDrain (module);
        checkLatePreset (module, 48000, 1440);
        checkLatePreset (module, 44100, 1478);
        checkLatePreset (module, 96000, 3104);
        std::puts ("PASS: 48 late preset restores during digital pre-roll");
        checkAutoLevel (module, 44100);
        checkAutoLevel (module, 48000);
        checkAutoLevel (module, 96000);
        checkStartupLevel (module, 48000, 1440);
        checkStartupLevel (module, 44100, 1478);
        checkStartupLevel (module, 96000, 3104);
        std::puts ("PASS: 72 startup level checks with low-level pre-roll");
        std::puts ("PASS: 48 startup latency changes and 1 mid-frame drain");
        std::puts ("PASS: 72 VST3 restarts, 6 model round trips, 24 Bypass transitions, 48 one-sided inputs");
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "VST3 restart failed: %s\n", e.what());
        return 1;
    }
}
