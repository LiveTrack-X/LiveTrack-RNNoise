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

namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;

void require (bool ok, const char* reason)
{
    if (! ok)
        throw std::runtime_error (reason);
}

struct Host final : IHostApplication
{
    std::atomic<uint32> references { 1 }; // owner outlives the component
    tresult PLUGIN_API queryInterface (const TUID iid, void** result) override
    {
        if (result == nullptr)
            return kInvalidArgument;
        *result = nullptr;
        if (! FUnknownPrivate::iidEqual (iid, IHostApplication_iid)
            && ! FUnknownPrivate::iidEqual (iid, FUnknown_iid))
            return kNoInterface;
        *result = static_cast<IHostApplication*> (this);
        addRef();
        return kResultOk;
    }

    uint32 PLUGIN_API addRef() override  { return ++references; }
    uint32 PLUGIN_API release() override { return --references; }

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

    std::vector<float> render (int samples, int seed, bool inPlace)
    {
        std::vector<float> source (samples * channels);
        std::vector<float> target (source.size(), std::numeric_limits<float>::quiet_NaN());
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
        std::puts ("PASS: 72 VST3 restarts");
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "VST3 restart failed: %s\n", e.what());
        return 1;
    }
}
