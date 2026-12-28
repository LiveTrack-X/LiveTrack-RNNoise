// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
//
// Standalone checks for DenoiseEngine (no JUCE): latency/alignment at
// 44.1/48/96 kHz, retroactive-grace latency, gate behaviour (including
// the gate stage switched off = pure denoising), resampler pass-through
// quality. Build with -DLIVETRACK_RNNOISE_BUILD_TESTS=ON, run ctest.
#include "DenoiseEngine.h"

// Embedded retrained-model blob (generated header), for the regression
// test below: the shipped blob must actually load.
#include "LiveTrackRNNoiseModelData.h"

#include <cmath>
#include <cstdio>
#include <memory>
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
               int blockSize = 512, RNNModel* retrainedModel = nullptr)
{
    DenoiseEngine engine;
    engine.prepare (rate, blockSize, 2, retrainedModel);

    Run run;
    run.latency = engine.getLatencySamples (params.retroBlocks, params.vadGateEnabled);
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

// A restored preset applies to the first rendered frame. Startup has no prior
// Mix or gate trajectory to crossfade from.
void checkInitialLevels (int index, RNNModel* model)
{
    std::mt19937 rng (967);
    std::uniform_real_distribution<float> noise (-0.4f, 0.4f);
    std::vector<float> input (12000);
    for (auto& sample : input)
        sample = noise (rng);
    input[0] = 0.74f;

    EngineParams p;
    p.modelIndex = index;
    p.vadGateEnabled = false;
    p.gateAttackMs = 100.0f;
    p.gateFloorGain = 0.001f;
    p.mix = 0.0f;
    const auto dry = runEngine (48000.0, input, p, 127, model);
    bool exact = true;
    for (size_t j = 0; j < input.size(); ++j)
    {
        const auto lag = static_cast<size_t> (dry.latency);
        const float expected = j < lag ? 0.0f : input[j - lag];
        exact = exact && dry.outL[j] == expected && dry.outR[j] == expected;
    }
    check (exact, "gate off: Mix zero is dry from sample one", dry.outL[dry.latency]);

    p.mix = 1.0f;
    const auto wet = runEngine (48000.0, input, p, 127, model);
    p.gateAttackMs = 0.0f;
    p.gateFloorGain = 1.0f;
    const auto instant = runEngine (48000.0, input, p, 127, model);
    check (wet.outL == instant.outL && wet.outR == instant.outR,
           "gate off: hidden attack and floor cannot affect startup");

    p.mix = 0.35f;
    const auto blended = runEngine (48000.0, input, p, 127, model);
    double worst = 0.0;
    for (size_t j = static_cast<size_t> (dry.latency); j < input.size(); ++j)
    {
        const float expected = 0.65f * input[j - dry.latency] + 0.35f * instant.outL[j];
        worst = std::max (worst, std::abs (static_cast<double> (blended.outL[j]) - expected));
    }
    check (worst < 1.0e-6, "initial Mix is active on the first frame", worst);

    // A live Mix change still has the 10 ms ramp. Calling prepare again on
    // that same instance must discard its previous level and FIFO history.
    DenoiseEngine engine;
    constexpr int block = 480;
    std::vector<float> output (input.size());
    auto process = [&] (bool automate) {
        engine.prepare (48000.0, block, 1, model);
        p.mix = 0.0f;
        for (size_t j = 0; j < input.size(); j += block)
        {
            if (automate && j == 10 * block)
                p.mix = 1.0f;
            const float* in[] = { input.data() + j };
            float* out[] = { output.data() + j };
            engine.process (in, out, block, p);
        }
    };
    process (true);
    double rampError = 0.0;
    for (size_t j = 0; j < output.size(); ++j)
    {
        // At 48 kHz one frame is queued after rendering.
        const auto elapsed = static_cast<int> (j) + 1 - 11 * block;
        const double mix = 1.0 - std::exp (-std::max (0, elapsed) / 480.0);
        const double expected = (1.0 - mix) * dry.outL[j] + mix * instant.outL[j];
        rampError = std::max (rampError, std::abs (output[j] - expected));
    }
    check (rampError < 0.0002, "automated Mix keeps its ramp after startup", rampError);
    process (false);
    check (output == dry.outL, "prepare discards the previous Mix and queued audio");

    p.vadGateEnabled = true;
    p.vadThreshold = 0.99f;
    p.gateFloorGain = 0.001f;
    p.gateReleaseMs = 500.0f;
    p.retroBlocks = 3;
    p.mix = 0.0f;
    std::vector<float> tick (4800, 0.0f);
    tick[0] = 0.2f;
    const auto quiet = runEngine (48000.0, tick, p, 127, model);
    check (std::abs (quiet.outL[quiet.latency] - tick[0] * p.gateFloorGain) < 1.0e-6f,
           "closed gate starts at the restored floor with retro", quiet.outL[quiet.latency]);
}

// Compare both stereo outputs against independent mono histories. Include a
// return to identical samples after divergence, and switch models twice.
// Restart at a non-frame boundary with different model, gate, Mix and
// lookahead settings. No output from the previous take may survive.
void checkUnavailableModel()
{
    constexpr int block = 257;
    for (int channels : { 1, 2 })
    {
        DenoiseEngine engine;
        engine.prepare (48000.0, block, channels, nullptr);
        check (engine.isModelReady (0) && ! engine.isModelReady (1),
               "an Original-only engine cannot report LiveTrack as ready");
        EngineParams params;
        params.vadGateEnabled = false;
        bool silent = true;
        for (int b = 0; b < 50; ++b)
        {
            float left[block], right[block];
            for (int i = 0; i < block; ++i)
            {
                left[i] = 0.3f * std::sin (0.04f * (b * block + i));
                right[i] = -left[i];
            }
            const float* read[] = { left, right };
            float* write[] = { left, right };
            params.modelIndex = 1;
            params.mix = b < 25 ? 1.0f : 0.0f;
            engine.process (read, write, block, params);
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < block; ++i)
                    silent &= write[ch][i] == 0.0f;
        }
        check (silent, "missing LiveTrack model mutes both wet and dry mixes", channels);
    }
}

void checkStreamReset (double rate, RNNModel* model)
{
    constexpr int block = 257;
    for (int channels : { 1, 2 })
    {
        DenoiseEngine engine;
        engine.reset();
        engine.prepare (rate, block, channels, model);
        std::mt19937 rng (15431);
        std::uniform_real_distribution<float> noise (-0.09f, 0.09f);
        bool equal = engine.isPrepared(), silent = true, active = false;
        for (int round = 0; round < 3; ++round)
        {
            DenoiseEngine fresh;
            fresh.prepare (rate, block, channels, model);
            EngineParams params;
            params.retroBlocks = 10;
            params.vadThreshold = 0.0f;
            params.gateReleaseMs = 500.0f;
            params.mix = 0.97f;
            for (int b = 0; b < 67; ++b)
            {
                float l[block], r[block];
                for (int i = 0; i < block; ++i)
                {
                    l[i] = noise (rng);
                    r[i] = noise (rng);
                }
                const float* ins[] = { l, r };
                float* outs[] = { l, r };
                params.modelIndex = model != nullptr && b >= 31 ? 1 : 0;
                engine.process (ins, outs, block, params);
            }

            engine.reset();
            engine.reset();
            params.modelIndex = model != nullptr && round != 0 ? 1 : 0;
            params.vadGateEnabled = round != 2;
            params.vadThreshold = 0.7f;
            params.retroBlocks = round == 1 ? 4 : 0;
            params.mix = round == 2 ? 0.0f : 0.97f;
            params.gainFloor = 0.04f;
            for (int b = 0; b < 120; ++b)
            {
                float l[block] {}, r[block] {}, outL[block], outR[block], refL[block], refR[block];
                // Include a take with immediate sound as well as long silent starts.
                if (round == 1 || b >= 66)
                    for (int i = 0; i < block; ++i)
                    {
                        l[i] = noise (rng);
                        r[i] = b < 80 ? l[i] : noise (rng);
                    }
                const float* ins[] = { l, r };
                float* outs[] = { outL, outR };
                float* refs[] = { refL, refR };
                if (model != nullptr && b == 95)
                    params.modelIndex = 1 - params.modelIndex;
                engine.process (ins, outs, block, params);
                fresh.process (ins, refs, block, params);
                for (int ch = 0; ch < channels; ++ch)
                    for (int i = 0; i < block; ++i)
                    {
                        equal &= outs[ch][i] == refs[ch][i];
                        if (round != 1 && b < 66)
                            silent &= outs[ch][i] == 0.0f;
                        active |= std::abs (outs[ch][i]) > 0.001f;
                    }
            }
        }
        check (equal && silent && active, channels == 1 ? "mono reset matches fresh instance"
                                                       : "stereo reset matches fresh instance", rate);
        engine.release();
        engine.reset();
        float l[] = { 0.9f }, r[] = { 0.7f };
        const float* in[] = { l, r };
        float* out[] = { l, r };
        engine.process (in, out, 1, {});
        check (l[0] == 0.0f && (channels == 1 || r[0] == 0.0f), "release cannot expose dry samples");
    }
}

void checkStereoHistory (double rate, RNNModel* model)
{
    constexpr int block = 257;
    DenoiseEngine stereo, left, right;
    stereo.prepare (rate, block, 2, model);
    left.prepare (rate, block, 1, model);
    right.prepare (rate, block, 1, model);
    EngineParams params;
    params.vadGateEnabled = false;
    params.mix = 0.95f;
    std::mt19937 rng (819);
    std::uniform_real_distribution<float> noise (-0.04f, 0.04f);
    bool matches = true, differs = false;
    for (int b = 0; b < 180; ++b)
    {
        float l[block], r[block], outL[block], outR[block], refL[block], refR[block];
        for (int j = 0; j < block; ++j)
        {
            l[j] = 0.14f * std::sin (0.031f * static_cast<float> (b * block + j)) + noise (rng);
            r[j] = l[j];
        }
        if (b == 42 || b == 98)
            r[201] += 0.45f;
        if (b >= 134 && b < 151)
            for (auto& x : r)
                x = noise (rng);
        params.modelIndex = model != nullptr && (b < 64 || b >= 120) ? 1 : 0;
        params.gainFloor = (b / 18) % 2 == 0 ? 0.0f : 0.04f;
        const float* inputs[] = { l, r };
        float* outputs[] = { outL, outR };
        float* refs[] = { refL, refR };
        stereo.process (inputs, outputs, block, params);
        left.process (inputs, refs, block, params);
        right.process (inputs + 1, refs + 1, block, params);
        for (int j = 0; j < block; ++j)
        {
            matches &= outL[j] == refL[j] && outR[j] == refR[j];
            differs |= refL[j] != refR[j];
        }
    }
    check (matches && differs, "stereo split, rejoin and model histories match independent mono", rate);
}

// Use independent RNNoise states as the reference so the comparison
// still exercises every silent frame even if both engine routes skip it.
void checkSilentLead (RNNModel* model)
{
    constexpr int size = 480;
    DenoiseEngine engine;
    engine.prepare (48000.0, size, 2, model);
    EngineParams params;
    params.modelIndex = model != nullptr ? 1 : 0;
    params.vadGateEnabled = false;
    std::mt19937 rng (1423);
    std::uniform_real_distribution<float> noise (-0.09f, 0.09f);
    bool same = true;
    for (int first : { 0, 1 })
    {
        if (first == 1)
            engine.reset();

        using State = std::unique_ptr<DenoiseState, decltype (&rnnoise_destroy)>;
        State ref[] = { State (rnnoise_create (model), rnnoise_destroy),
                        State (rnnoise_create (model), rnnoise_destroy) };
        if (! ref[0] || ! ref[1])
        {
            check (false, "silent lead reference states");
            return;
        }
        float previous[2][size] {};
        float blank[size] {};
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < 5; ++i)
                rnnoise_process_frame (ref[ch].get(), previous[ch], blank);
        }

        bool heard[2] {};
        for (int frame = 0; frame < 124; ++frame)
        {
            float input[2][size] {}, output[2][size];
            const float* src[] = { input[0], input[1] };
            float* dst[] = { output[0], output[1] };
            if (frame == 25)
                input[first][size - 1] = 0.000004f;
            if ((frame >= 30 && frame < 52) || frame >= 92)
                for (auto& x : input[first])
                    x = noise (rng);
            if (frame >= 71)
                for (auto& x : input[1 - first])
                    x = noise (rng);

            params.gainFloor = frame % 3 == 0 ? 0.0f : 0.09f;
            engine.process (src, dst, size, params);
            for (int ch = 0; ch < 2; ++ch)
            {
                // The frame FIFO adds one hop to RNNoise's own delay.
                for (int j = 0; j < size; ++j)
                {
                    same &= output[ch][j] == previous[ch][j] * (1.0f / 32767.0f);
                    heard[ch] |= std::abs (output[ch][j]) > 0.001f;
                    input[ch][j] *= 32767.0f;
                }
                rnnoise_set_gain_floor (ref[ch].get(), params.gainFloor);
                rnnoise_process_frame (ref[ch].get(), previous[ch], input[ch]);
            }
        }
        same &= heard[0] && heard[1];
    }
    check (same, "empty channels, staggered connections and pauses match continuous RNNoise",
           params.modelIndex);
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

void checkModelTiming (double rate, RNNModel* model)
{
    constexpr int block = 257;
    DenoiseEngine fixed, switching;
    fixed.prepare (rate, block, 1, model);
    switching.prepare (rate, block, 1, model);
    EngineParams p;
    p.vadGateEnabled = false;
    p.mix = 0.0f;
    std::mt19937 rng (409);
    std::uniform_real_distribution<float> noise (-0.07f, 0.07f);
    bool aligned = true;
    const int blocks = static_cast<int> (rate / block);
    for (int b = 0; b < blocks; ++b)
    {
        float input[block], ref[block], out[block];
        for (auto& sample : input)
            sample = noise (rng);
        const float* read[] = { input };
        float* a[] = { ref };
        float* z[] = { out };
        p.modelIndex = 1;
        fixed.process (read, a, block, p);
        if (b > blocks / 3)
            p.modelIndex = (b / 13) % 2;
        switching.process (read, z, block, p);
        for (int j = 0; j < block; ++j)
            aligned &= ref[j] == out[j];
    }
    check (aligned, "mid-frame model switches preserve dry timing", rate);
}

void checkModelReturn (int initial, RNNModel* model)
{
    DenoiseEngine engine;
    engine.prepare (48000.0, 480, 1, model);
    EngineParams p;
    p.vadGateEnabled = false;
    p.gainFloor = 1.0f;
    p.mix = 1.0f;
    float lastPeak = 0.0f, firstPeak = 0.0f;
    for (int b = 0; b < 170; ++b)
    {
        float input[480] {}, output[480];
        if (b < 50)
            for (int j = 0; j < 480; ++j)
                input[j] = 0.15f * std::sin (0.0284f * static_cast<float> (b * 480 + j));
        p.modelIndex = (b < 50 || b >= 150) ? initial : 1 - initial;
        const float* read[] = { input };
        float* write[] = { output };
        engine.process (read, write, 480, p);
        for (float sample : output)
        {
            if (b == 51)
                firstPeak = std::max (firstPeak, std::abs (sample));
            if (b >= 149)
                lastPeak = std::max (lastPeak, std::abs (sample));
        }
    }
    check (firstPeak > 0.08f, "in-flight wet audio survives model switch", firstPeak);
    check (lastPeak < 1.0e-5f, "returning to a model cannot replay old audio", lastPeak);
}
} // namespace

int main()
{
    checkUnavailableModel();
    checkInitialLevels (0, nullptr);
    checkSilentLead (nullptr);
    checkStereoHistory (48000.0, nullptr);
    checkStreamReset (48000.0, nullptr);
    // --- Defaults: VAD threshold 60 % (not werman's 85 %) -------------------
    // Lower than the original plug-in so singing / female voices pass
    // the gate; the adjustable range stays 0-100 %.
    {
        const EngineParams p;
        check (p.vadThreshold == 0.6f, "default VAD threshold == 60%", p.vadThreshold);
    }

    // --- 48 kHz dry alignment: fixed 1440-sample latency -------------------
    {
        std::vector<float> in (48000, 0.0f);
        in[10000] = 1.0f;
        EngineParams p;
        p.mix = 0.0f;
        p.vadGateEnabled = false; // isolate alignment: the gate stage sits
                                  // after Mix and would gate the dry signal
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

    // Exercise startup and repeated history, dry, output and host-queue
    // wraps with very different capacities. Include partial final blocks.
    for (double rate : { 8000.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::vector<float> input (static_cast<size_t> (rate / 2) + 311);
        std::mt19937 rng (514);
        std::uniform_real_distribution<float> dist (-0.2f, 0.2f);
        for (auto& sample : input)
            sample = dist (rng);
        EngineParams p;
        p.mix = 0.73f;
        p.vadGateEnabled = false;
        const auto large = runEngine (rate, input, p, 4096);
        const auto small = runEngine (rate, input, p, 37);
        check (large.latency == small.latency && allFinite (small.outL)
                   && small.outL == large.outL && small.outR == large.outR
                   && rms (small.outL, small.outL.size() / 2, small.outL.size()) > 0.001,
               "sample rings independent of capacity and block boundaries", rate);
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
        p.vadGateEnabled = false; // isolate resampler alignment/level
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
        EngineParams p; // defaults: threshold 60%, mix 100%
        const auto run = runEngine (44100.0, in, p);
        check (allFinite (run.outL) && allFinite (run.outR), "44.1k wet finite");
        check (rms (run.outL, 22050, in.size()) < rms (in, 22050, in.size()),
               "44.1k wet suppresses noise",
               rms (run.outL, 22050, in.size()) / rms (in, 22050, in.size()));
    }

    // --- Gate Floor: closed gate settles at the configured floor -----------
    {
        std::mt19937 rng (31);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        std::vector<float> in (48000 * 2);
        for (auto& s : in)
            s = dist (rng);

        auto closedRms = [&] (float floorGain) {
            EngineParams p;
            p.vadThreshold = 0.99f; // gate stays closed on noise
            p.gateFloorGain = floorGain;
            const auto run = runEngine (48000.0, in, p);
            return rms (run.outL, 48000, in.size());
        };
        const double rms0db = closedRms (1.0f);      // 0 dB floor = no gating
        const double rms20db = closedRms (0.1f);     // default -20 dB
        const double rms60db = closedRms (0.001f);   // -60 dB, near mute
        check (std::abs (rms20db / rms0db - 0.1) < 0.01,
               "gate floor -20dB (default) leaves 0.1x, not silence",
               rms20db / rms0db);
        check (rms60db / rms0db > 0.0005 && rms60db / rms0db < 0.002,
               "gate floor -60dB leaves 0.001x", rms60db / rms0db);
        check (rms20db > 0.0, "closed gate at default floor is not silent", rms20db);
    }

    // --- Gate Attack/Release smoothing times are effective ------------------
    {
        std::mt19937 rng (77);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        std::vector<float> in (48000 * 2);
        for (auto& s : in)
            s = dist (rng);

        // Attack: gate starts at the floor and opens (threshold 0);
        // a slow attack must leave the first 100 ms much quieter.
        auto earlyRms = [&] (float attackMs) {
            EngineParams p;
            p.vadThreshold = 0.0f;
            p.gateAttackMs = attackMs;
            const auto run = runEngine (48000.0, in, p);
            return rms (run.outL, 1440, 1440 + 4800);
        };
        const double fastAttack = earlyRms (0.0f);
        const double slowAttack = earlyRms (100.0f);
        check (fastAttack > slowAttack * 1.5, "gate attack time slows opening",
               fastAttack / slowAttack);

        // Release: open gate (threshold 0) is forced closed halfway by
        // raising the threshold; a slow release must stay louder right
        // after the switch than an instant one.
        auto releaseRms = [&] (float releaseMs) {
            std::vector<float> out (in.size(), 0.0f);
            DenoiseEngine engine;
            engine.prepare (48000.0, 4096, 2, nullptr);
            EngineParams p;
            p.vadThreshold = 0.0f;
            p.gateFloorGain = 0.001f; // -60 dB
            p.gateReleaseMs = releaseMs;
            for (size_t pos = 0; pos < in.size(); pos += 512)
            {
                if (pos >= in.size() / 2)
                    p.vadThreshold = 0.99f;
                const int n = static_cast<int> (std::min (static_cast<size_t> (512),
                                                          in.size() - pos));
                const float* inPtrs[2] = { in.data() + pos, in.data() + pos };
                float* outPtrs[2] = { out.data() + pos, out.data() + pos };
                engine.process (inPtrs, outPtrs, n, p);
            }
            // 250..350 ms after the switch (plus engine latency): past
            // the 200 ms grace period, so the gate is closing/closed.
            return rms (out, in.size() / 2 + 1440 + 12000,
                        in.size() / 2 + 1440 + 16800);
        };
        const double fastRelease = releaseRms (0.0f);
        const double slowRelease = releaseRms (500.0f);
        check (slowRelease > fastRelease * 5.0, "gate release time slows closing",
               slowRelease / fastRelease);
    }

    // --- Gate off: pure denoising, VAD parameters have no effect -----------
    {
        std::mt19937 rng (99);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        std::vector<float> in (48000 * 2);
        for (auto& s : in)
            s = dist (rng);

        // Strictest gate settings, but the gate stage is off: the silent
        // (non-voice) material must not be muted to the gate floor.
        EngineParams off;
        off.vadGateEnabled = false;
        off.vadThreshold = 0.99f;
        off.graceBlocks = 0;
        off.retroBlocks = 10; // must not add latency while the gate is off
        const auto runOff = runEngine (48000.0, in, off);

        // Same settings with the gate on: closed gate, floor applied.
        EngineParams on = off;
        on.vadGateEnabled = true;
        on.retroBlocks = 0;
        const auto runOn = runEngine (48000.0, in, on);

        // Gate on with threshold 0 (always open) is the pure-denoise
        // reference the gate-off output should match.
        EngineParams open;
        open.vadThreshold = 0.0f;
        const auto runOpen = runEngine (48000.0, in, open);

        const double offRms = rms (runOff.outL, 24000, in.size());
        const double onRms = rms (runOn.outL, 24000, in.size());
        const double openRms = rms (runOpen.outL, 24000, in.size());
        check (allFinite (runOff.outL), "gate-off output finite");
        check (offRms > onRms * 3.0, "gate off does not mute non-voice material",
               offRms / onRms);
        check (offRms / openRms > 0.95 && offRms / openRms < 1.05,
               "gate off matches pure denoising level", offRms / openRms);

        // Threshold/grace/retro variations must not change gate-off
        // output at all (bit-identical).
        EngineParams offAlt;
        offAlt.vadGateEnabled = false;
        offAlt.vadThreshold = 0.0f;
        offAlt.graceBlocks = 500;
        offAlt.retroBlocks = 0;
        const auto runOffAlt = runEngine (48000.0, in, offAlt);
        double maxDiff = 0.0;
        for (size_t i = 0; i < in.size(); ++i)
            maxDiff = std::max (maxDiff, std::abs (static_cast<double> (runOff.outL[i])
                                                   - runOffAlt.outL[i]));
        check (maxDiff == 0.0, "gate off: VAD params do not affect output", maxDiff);

        // Latency: retroactive grace is removed with the gate, and the
        // actual impulse position matches the reported value.
        check (runOff.latency == 1440, "gate off reported latency ignores retro",
               runOff.latency);
        std::vector<float> impulse (48000, 0.0f);
        impulse[10000] = 1.0f;
        EngineParams dryOff = off;
        dryOff.mix = 0.0f;
        const auto runImpulse = runEngine (48000.0, impulse, dryOff);
        check (argMaxAbs (runImpulse.outL) == 10000 + 1440,
               "gate off impulse at base latency (no retro delay)",
               argMaxAbs (runImpulse.outL));
        check (std::abs (runImpulse.outL[10000 + 1440] - 1.0f) < 1e-4f,
               "gate off impulse not gated", runImpulse.outL[10000 + 1440]);
    }

    // --- Gate toggle mid-stream: off un-mutes, output stays finite ---------
    {
        std::mt19937 rng (5);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        std::vector<float> in (48000 * 2);
        for (auto& s : in)
            s = dist (rng);
        std::vector<float> out (in.size(), 0.0f);

        DenoiseEngine engine;
        engine.prepare (48000.0, 4096, 2, nullptr);
        EngineParams p;
        p.vadThreshold = 0.99f; // gate closed while enabled
        p.retroBlocks = 5;
        for (size_t pos = 0; pos < in.size(); pos += 512)
        {
            if (pos >= in.size() / 2)
                p.vadGateEnabled = false; // toggle off halfway (latency drops)
            const int n = static_cast<int> (std::min (static_cast<size_t> (512),
                                                      in.size() - pos));
            const float* inPtrs[2] = { in.data() + pos, in.data() + pos };
            float* outPtrs[2] = { out.data() + pos, out.data() + pos };
            engine.process (inPtrs, outPtrs, n, p);
        }
        check (allFinite (out), "gate toggle output finite");
        const double gatedRms = rms (out, 24000, 48000);
        const double ungatedRms = rms (out, 72000, out.size());
        check (ungatedRms > gatedRms * 3.0, "toggling gate off un-mutes",
               ungatedRms / gatedRms);
        check (engine.getLatencySamples (5, false) == 1440
                   && engine.getLatencySamples (5, true) == 1440 + 5 * 480,
               "latency report follows gate state",
               engine.getLatencySamples (5, true));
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

    // --- Retrained model blob actually loads and runs -----------------------
    // Regression test for the withdrawn builds 46b2879 and eda85a8. The blob's
    // dense_out/vad_dense layers are 1536-wide ([conv2,gru1,gru2,gru3]
    // concat, the training architecture) but the stock RNNoise v0.2
    // tarball init expected 384, so rnnoise_create returned NULL and
    // DenoiseEngine silently fell back to Original -- selecting
    // "LiveTrack RNNoise" actually ran the stock model. The blob ships
    // in this repository, so it must be embedded and must load.
    {
        check (LIVETRACK_RNNOISE_HAS_MODEL == 1, "retrained model blob embedded",
               LIVETRACK_RNNOISE_HAS_MODEL);
#if LIVETRACK_RNNOISE_HAS_MODEL
        RNNModel* model = rnnoise_model_from_buffer (kLiveTrackRNNoiseModelData,
                                                     kLiveTrackRNNoiseModelDataSize);
        check (model != nullptr, "retrained model buffer wrapped");
        DenoiseState* state = model != nullptr ? rnnoise_create (model) : nullptr;
        check (state != nullptr, "retrained model state created (not NULL fallback)");

        // Speech-like harmonic + noise input, int16-scaled as RNNoise expects.
        std::mt19937 rng (2026);
        std::uniform_real_distribution<float> dist (-2000.0f, 2000.0f);
        auto makeInput = [&] {
            std::vector<float> in (48000 * 2);
            for (size_t i = 0; i < in.size(); ++i)
                in[i] = 8000.0f * std::sin (2.0f * 3.14159265f * 220.0f
                                            * static_cast<float> (i) / 48000.0f)
                      + 3000.0f * std::sin (2.0f * 3.14159265f * 440.0f
                                            * static_cast<float> (i) / 48000.0f)
                      + dist (rng);
            return in;
        };

        if (state != nullptr)
        {
            const auto in = makeInput();
            std::vector<float> out (in.size(), 0.0f);
            float vad = -1.0f;
            for (size_t pos = 0; pos + 480 <= in.size(); pos += 480)
                vad = rnnoise_process_frame (state, out.data() + pos, in.data() + pos);
            check (allFinite (out), "retrained model output finite");
            check (vad >= 0.0f && vad <= 1.0f, "retrained model VAD in [0,1]", vad);
            check (rms (out, 24000, out.size()) > 0.0, "retrained model output not silent",
                   rms (out, 24000, out.size()));
            rnnoise_destroy (state);
        }

        // Through DenoiseEngine: modelIndex 1 must produce audibly
        // different output from modelIndex 0 (Original). Identical
        // output is exactly what the silent-fallback bug produced.
        {
            std::vector<float> in (48000 * 2);
            std::mt19937 rng2 (2026);
            std::uniform_real_distribution<float> dist2 (-0.06f, 0.06f);
            for (size_t i = 0; i < in.size(); ++i)
                in[i] = 0.25f * std::sin (2.0f * 3.14159265f * 220.0f
                                          * static_cast<float> (i) / 48000.0f)
                      + 0.09f * std::sin (2.0f * 3.14159265f * 440.0f
                                          * static_cast<float> (i) / 48000.0f)
                      + dist2 (rng2);
            EngineParams p;
            p.vadGateEnabled = false; // isolate the denoising model itself
            p.gainFloor = 0.0f;       // MAX: no attenuation limit
            p.modelIndex = 0;
            const auto runOriginal = runEngine (48000.0, in, p, 512, model);
            p.modelIndex = 1;
            const auto runRetrained = runEngine (48000.0, in, p, 512, model);
            double maxDiff = 0.0;
            for (size_t i = 0; i < in.size(); ++i)
                maxDiff = std::max (maxDiff, std::abs (static_cast<double> (runOriginal.outL[i])
                                                       - runRetrained.outL[i]));
            check (allFinite (runRetrained.outL), "engine retrained-model output finite");
            check (maxDiff > 0.01, "engine model 1 differs from Original (no silent fallback)",
                   maxDiff);
        }

        if (model != nullptr)
        {
            for (double rate : { 44100.0, 48000.0, 96000.0 })
            {
                checkStereoHistory (rate, model);
                checkStreamReset (rate, model);
                checkModelTiming (rate, model);
            }
            checkInitialLevels (1, model);
            checkSilentLead (model);
            checkModelReturn (0, model);
            checkModelReturn (1, model);
            rnnoise_model_free (model);
        }
#endif
    }

    std::printf ("%s (%d failures)\n", failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
