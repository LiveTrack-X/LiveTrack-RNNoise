// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
//
// Standalone checks for DenoiseEngine (no JUCE): latency/alignment at
// 44.1/48/96 kHz, retroactive-grace latency, gate behaviour, resampler
// pass-through quality. Build with -DLIVETRACK_RNNOISE_BUILD_TESTS=ON, run ctest.
#include "DenoiseEngine.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace livetrack_rnnoise;

namespace {
int failures = 0;

void check (bool ok, const char* name, double detail = 0.0)
{
    std::printf ("[%s] %s (%.4f)\n", ok ? "PASS" : "FAIL", name, detail);
    if (! ok)
        ++failures;
}

struct Run
{
    std::vector<float> outL, outR;
    int latency = 0;
};

/** Feeds mono input (duplicated to stereo) in host-like blocks. */
Run runEngine (double rate, const std::vector<float>& input, const EngineParams& params,
               int blockSize = 512)
{
    DenoiseEngine engine;
    engine.prepare (rate, 4096, 2, nullptr);

    Run run;
    run.latency = engine.getLatencySamples (params.retroBlocks);
    run.outL.assign (input.size(), 0.0f);
    run.outR.assign (input.size(), 0.0f);

    for (size_t pos = 0; pos < input.size(); pos += static_cast<size_t> (blockSize))
    {
        const int n = static_cast<int> (std::min (static_cast<size_t> (blockSize),
                                                  input.size() - pos));
        const float* inPtrs[2] = { input.data() + pos, input.data() + pos };
        float* outPtrs[2] = { run.outL.data() + pos, run.outR.data() + pos };
        engine.process (inPtrs, outPtrs, n, params);
    }
    return run;
}

int argMaxAbs (const std::vector<float>& v)
{
    int best = 0;
    for (int i = 1; i < static_cast<int> (v.size()); ++i)
        if (std::abs (v[static_cast<size_t> (i)]) > std::abs (v[static_cast<size_t> (best)]))
            best = i;
    return best;
}

double rms (const std::vector<float>& v, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to && i < v.size(); ++i)
        sum += static_cast<double> (v[i]) * v[i];
    return std::sqrt (sum / static_cast<double> (to - from));
}

bool allFinite (const std::vector<float>& v)
{
    for (float s : v)
        if (! std::isfinite (s))
            return false;
    return true;
}
} // namespace

int main()
{
    // --- 48 kHz dry alignment: fixed 1440-sample latency -------------------
    {
        std::vector<float> in (48000, 0.0f);
        in[10000] = 1.0f;
        EngineParams p;
        p.mix = 0.0f;
        const auto run = runEngine (48000.0, in, p);
        check (run.latency == 1440, "48k reported latency == 1440", run.latency);
        check (argMaxAbs (run.outL) == 10000 + 1440, "48k dry impulse at +1440",
               argMaxAbs (run.outL));
        check (std::abs (run.outL[10000 + 1440] - 1.0f) < 1e-6f, "48k dry impulse amplitude",
               run.outL[10000 + 1440]);
    }

    // --- Retroactive grace adds exactly its latency ------------------------
    {
        std::vector<float> in (48000, 0.0f);
        in[10000] = 1.0f;
        EngineParams p;
        p.mix = 0.0f;
        p.retroBlocks = 2; // 20 ms
        const auto run = runEngine (48000.0, in, p);
        check (run.latency == 1440 + 960, "retro 20ms reported latency", run.latency);
        check (argMaxAbs (run.outL) == 10000 + 2400, "retro 20ms impulse position",
               argMaxAbs (run.outL));
        for (int block : { 64, 128, 1024, 4096 })
        {
            const auto r = runEngine (48000.0, in, p, block);
            char name[96];
            std::snprintf (name, sizeof (name), "retro latency exact at block %d", block);
            check (argMaxAbs (r.outL) == 10000 + 2400, name, argMaxAbs (r.outL));
        }
    }

    // --- Gate: loud noise, strict threshold attenuates hard ----------------
    {
        std::mt19937 rng (42);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        std::vector<float> in (48000 * 2);
        for (auto& s : in)
            s = dist (rng);

        EngineParams open;
        open.vadThreshold = 0.0f; // gate always open
        const auto runOpen = runEngine (48000.0, in, open);

        EngineParams shut;
        shut.vadThreshold = 0.99f; // gate (almost) always closed to -20 dB floor
        const auto runShut = runEngine (48000.0, in, shut);

        const double inRms = rms (in, 24000, in.size());
        const double openRms = rms (runOpen.outL, 24000, in.size());
        const double shutRms = rms (runShut.outL, 24000, in.size());
        check (allFinite (runOpen.outL) && allFinite (runShut.outL), "gate outputs finite");
        check (openRms < inRms, "denoise reduces noise RMS (gate open)", openRms / inRms);
        check (shutRms < openRms * 0.5, "closed gate attenuates further (floor)",
               shutRms / openRms);
    }

    // --- Non-48 kHz: alignment vs reported latency + pass-through ----------
    for (double rate : { 44100.0, 96000.0, 22050.0 })
    {
        const int total = static_cast<int> (rate * 2);
        std::vector<float> in (static_cast<size_t> (total), 0.0f);
        const int impulseAt = static_cast<int> (rate / 2);
        in[static_cast<size_t> (impulseAt)] = 1.0f;

        EngineParams p;
        p.mix = 0.0f;
        const auto run = runEngine (rate, in, p);
        const int peak = argMaxAbs (run.outL);
        char name[128];
        std::snprintf (name, sizeof (name), "%.0f Hz dry impulse near reported latency", rate);
        check (std::abs (peak - (impulseAt + run.latency)) <= 4, name,
               peak - (impulseAt + run.latency));
        check (allFinite (run.outL), "resampled output finite", rate);

        // Sine pass-through (dry): resamplers should preserve level.
        std::vector<float> sine (static_cast<size_t> (total));
        for (int i = 0; i < total; ++i)
            sine[static_cast<size_t> (i)] =
                0.5f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i)
                                 / static_cast<float> (rate));
        const auto runSine = runEngine (rate, sine, p);
        const double ratio = rms (runSine.outL, static_cast<size_t> (total / 2),
                                  static_cast<size_t> (total))
                           / rms (sine, static_cast<size_t> (total / 2),
                                  static_cast<size_t> (total));
        std::snprintf (name, sizeof (name), "%.0f Hz dry sine level preserved", rate);
        check (ratio > 0.95 && ratio < 1.05, name, ratio);
    }

    // --- Wet path at 44.1 kHz stays finite and suppresses noise ------------
    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        std::vector<float> in (44100 * 2);
        for (auto& s : in)
            s = dist (rng);
        EngineParams p; // defaults: threshold 85%, mix 100%
        const auto run = runEngine (44100.0, in, p);
        check (allFinite (run.outL) && allFinite (run.outR), "44.1k wet finite");
        check (rms (run.outL, 22050, in.size()) < rms (in, 22050, in.size()),
               "44.1k wet suppresses noise",
               rms (run.outL, 22050, in.size()) / rms (in, 22050, in.size()));
    }

    // --- Attenuation limit: band-gain floor caps suppression ---------------
    {
        std::mt19937 rng (123);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        std::vector<float> in (48000 * 2);
        for (auto& s : in)
            s = dist (rng);

        EngineParams unlimited;
        unlimited.vadThreshold = 0.0f;
        unlimited.gainFloor = 0.0f; // MAX
        const auto runMax = runEngine (48000.0, in, unlimited);

        EngineParams limited;
        limited.vadThreshold = 0.0f;
        limited.gainFloor = 0.5012f; // 6 dB limit
        const auto runLim = runEngine (48000.0, in, limited);

        const double inRms = rms (in, 24000, in.size());
        const double maxRms = rms (runMax.outL, 24000, in.size());
        const double limRms = rms (runLim.outL, 24000, in.size());
        check (limRms > maxRms * 3.0, "6dB limit leaves much more signal than MAX",
               limRms / maxRms);
        check (limRms / inRms > 0.35 && limRms / inRms < 0.75,
               "6dB limit output near -6dB of input", limRms / inRms);
    }

    std::printf ("%s (%d failures)\n", failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
