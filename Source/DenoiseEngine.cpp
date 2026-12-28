// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#include "DenoiseEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace livetrack_rnnoise {

namespace {
size_t nextPow2 (size_t v)
{
    size_t p = 1;
    while (p < v)
        p *= 2;
    return p;
}
constexpr double kPi = 3.14159265358979323846;
} // namespace

//==============================================================================
// SincResampler
//==============================================================================
void DenoiseEngine::SincResampler::prepare (double inRate, double outRate, int maxBlock)
{
    step = inRate / outRate;

    // Low-pass kernel: Blackman-windowed sinc, cutoff just below the
    // lower of the two Nyquist frequencies, tabulated over fractional
    // phases and normalised to unity DC gain per phase.
    const double cutoff = 0.90 * (outRate < inRate ? outRate / inRate : 1.0);
    coeffs.assign (static_cast<size_t> (kPhases + 1) * kTaps, 0.0f);
    for (int phase = 0; phase <= kPhases; ++phase)
    {
        const double frac = static_cast<double> (phase) / kPhases;
        double sum = 0.0;
        for (int tap = 0; tap < kTaps; ++tap)
        {
            // Distance from the output position to this tap's input sample.
            // Taps cover input offsets [-(kHalfLength-1) .. +kHalfLength]
            // around the output position, so the kernel is centred and the
            // stream delay is kHalfLength input samples.
            const double d = frac - (tap - kHalfLength + 1);
            const double z = kPi * cutoff * d;
            const double window = std::abs (d) <= kHalfLength
                ? 0.42 + 0.5 * std::cos (kPi * d / kHalfLength)
                       + 0.08 * std::cos (2.0 * kPi * d / kHalfLength)
                : 0.0;
            const double value = cutoff * (std::abs (z) < 1.0e-12 ? 1.0 : std::sin (z) / z) * window;
            coeffs[static_cast<size_t> (phase * kTaps + tap)] = static_cast<float> (value);
            sum += value;
        }
        for (int tap = 0; tap < kTaps; ++tap)
            coeffs[static_cast<size_t> (phase * kTaps + tap)] /= static_cast<float> (sum);
    }

    const size_t capacity = nextPow2 (static_cast<size_t> (maxBlock) + 4 * kTaps);
    historyMask = capacity - 1;
    history.assign (capacity + kTaps - 1, 0.0f);
    reset();
}

void DenoiseEngine::SincResampler::reset()
{
    std::fill (history.begin(), history.end(), 0.0f);
    written = 0;
    nextOutPos = -static_cast<double> (kHalfLength); // stream delay = kHalfLength input samples
}

template <int Count>
void DenoiseEngine::SincResampler::render (float* out)
{
    // Independent outputs can run in parallel without reordering any sums.
    // Advance the position once per sample, including at block boundaries.
    const float* samples[Count];
    const float* kernel[Count];
    float blend[Count];
    bool interpolate = false;
    for (int i = 0; i < Count; ++i)
    {
        const double base = std::floor (nextOutPos);
        const double frac = nextOutPos - base;
        const int phase = std::min (kPhases - 1, static_cast<int> (frac * kPhases));
        blend[i] = static_cast<float> (frac * kPhases - phase);
        interpolate = interpolate || blend[i] != 0.0f;
        kernel[i] = coeffs.data() + static_cast<size_t> (phase * kTaps);

        // Before the stream starts, negative positions wrap onto zeros.
        const auto first = static_cast<uint64_t> (static_cast<int64_t> (base) - kHalfLength + 1);
        samples[i] = history.data() + (first & historyMask);
        nextOutPos += step;
    }

    float sums[Count] {};
    if (interpolate)
    {
        for (int tap = 0; tap < kTaps; ++tap)
            for (int i = 0; i < Count; ++i)
            {
                const float a = kernel[i][tap];
                const float b = kernel[i][tap + kTaps];
                sums[i] += samples[i][tap] * (a + blend[i] * (b - a));
            }
    }
    else
    {
        // Exact table phases, e.g. 48 <-> 96 kHz.
        for (int tap = 0; tap < kTaps; ++tap)
            for (int i = 0; i < Count; ++i)
                sums[i] += samples[i][tap] * kernel[i][tap];
    }
    std::copy_n (sums, Count, out);
}

int DenoiseEngine::SincResampler::process (const float* in, int n, float* out)
{
    for (int i = 0; i < n; ++i)
        history[(written + static_cast<uint64_t> (i)) & historyMask] = in[i];

    // Mirror the ring's first 127 samples after its end. This keeps every
    // 128-tap input window contiguous, even if it straddles the wrap point.
    const auto start = written & historyMask;
    if (start < kTaps - 1 || start + static_cast<uint64_t> (n) > historyMask + 1)
        std::copy_n (history.data(), kTaps - 1, history.data() + historyMask + 1);
    written += static_cast<uint64_t> (n);

    int produced = 0;
    const double end = static_cast<double> (written);
    // Leave a step of headroom for rounding, then finish one output at a
    // time. Never wait for a full group or add a sample of buffering.
    while (nextOutPos + kHalfLength + 4 * step < end)
    {
        render<4> (out + produced);
        produced += 4;
    }
    while (nextOutPos + kHalfLength < end)
        render<1> (out + produced++);
    return produced;
}

//==============================================================================
// DenoiseEngine
//==============================================================================
DenoiseEngine::~DenoiseEngine()
{
    release();
}

void DenoiseEngine::prepare (double hostSampleRate, int maxBlockSize, int channelsIn,
                             RNNModel* retrainedModel)
{
    release();

    hostRate = hostSampleRate;
    numChannels = std::min (2, std::max (1, channelsIn));
    resampled = std::abs (hostRate - 48000.0) > 0.5;
    const int maxBlock = std::max (1, maxBlockSize);
    const int max48 = static_cast<int> (std::ceil (maxBlock * 48000.0 / hostRate)) + 16;

    for (int ch = 0; ch < 2; ++ch)
    {
        auto& c = channels[ch];
        c.states[0] = rnnoise_create (nullptr);
        c.states[1] = retrainedModel != nullptr ? rnnoise_create (retrainedModel) : nullptr;

        c.to48k.prepare (hostRate, 48000.0, maxBlock);
        c.from48k.prepare (48000.0, hostRate, max48);
        c.scratchIn.assign (static_cast<size_t> (maxBlock), 0.0f);
        c.scratch48In.assign (static_cast<size_t> (max48) + 16, 0.0f);
        c.scratch48Out.assign (static_cast<size_t> (max48) + 16, 0.0f);
        c.scratchHostOut.assign (static_cast<size_t> (maxBlock) + 64, 0.0f);
        std::memset (c.inputFifo, 0, sizeof (c.inputFifo));
        c.dryHistory.assign (4096, 0.0f);
        c.dryWritten = 0;
        c.outputFifo.assign (nextPow2 (static_cast<size_t> (max48) + 4 * kFrameSize), 0.0f);
        c.outputRead = 0;
        c.outputWrite = kFrameSize; // primed with one frame of silence

        // The host-rate queue absorbs resampler count jitter; its priming
        // is part of the reported latency on the resampled path.
        hostPrime = resampled ? 32 : 0;
        c.hostQueue.assign (nextPow2 (static_cast<size_t> (maxBlock) + 1024), 0.0f);
        c.hostQueueRead = 0;
        c.hostQueueWrite = static_cast<uint32_t> (hostPrime);
    }

    if (channels[0].states[0] == nullptr || (numChannels == 2 && channels[1].states[0] == nullptr))
        return; // leave the processor unprepared so it can mute the stream

    if (numChannels == 2)
        stereoWork = livetrack_create_pair (channels[0].states[1], channels[1].states[1]);

    // Prime the same five frames as before. The last frame also tests
    // whether another zero frame would leave the entire state unchanged.
    // A different implementation can always take the regular path.
    float silent[kFrameSize] = {};
    float dummy[kFrameSize];
    silentStateIsFixed = true;
    for (int i = 0; i < 2; ++i)
    {
        auto& initial = initialState[i];
        if (channels[0].states[i] == nullptr)
            continue;

        initial.resize (static_cast<size_t> (rnnoise_get_size()));
        for (auto& c : channels)
            if (auto* st = c.states[i])
            {
                for (int j = 0; j < 4; ++j)
                    rnnoise_process_frame (st, dummy, silent);

                std::memcpy (initial.data(), st, initial.size());
                const auto vad = rnnoise_process_frame (st, dummy, silent);
                if (vad != 0.0f || std::memcmp (dummy, silent, sizeof (silent)) != 0
                    || std::memcmp (initial.data(), st, initial.size()) != 0)
                    silentStateIsFixed = false;
            }

        // V0.2 keeps the mutable history inline. Reset restores the
        // original channel-zero state, including on the regular path.
        std::memcpy (initial.data(), channels[0].states[i], initial.size());
    }

    frameQueue.assign (64, Frame {});
    mixSmooth = static_cast<float> (std::exp (-1.0 / (48000.0 * 0.010)));    // 10 ms
    resetQueues();
    prepared = true;
}

void DenoiseEngine::resetQueues() noexcept
{
    queueHead = 0;
    queueSize = 0;
    currentRetroBlocks = 0;
    currentModel = 0;
    sharedHistory = numChannels == 2;
    initialSilenceMask = silentStateIsFixed ? (1 << numChannels) - 1 : 0;
    inputFifoWrite = 0;
    frameIndex = 0;
    lastVoiceFrame = 0;
    hasVoiceFrame = false;
    gateWasEnabled = true;

    levelsInitialized = false;
    gateGain = mixSmoothed = 1.0f;
}

void DenoiseEngine::reset() noexcept
{
    if (! prepared)
        return;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = channels[ch];
        for (int i = 0; i < 2; ++i)
            if (c.states[i] != nullptr && ! initialState[i].empty())
                std::memcpy (c.states[i], initialState[i].data(), initialState[i].size());

        if (resampled)
        {
            c.to48k.reset();
            c.from48k.reset();
        }
        // Only the priming samples can be read before the next write.
        // Reset indices also discard partial frames and queued lookahead.
        c.dryWritten = 0;
        c.outputRead = 0;
        c.outputWrite = kFrameSize;
        std::fill_n (c.outputFifo.begin(), kFrameSize, 0.0f);
        c.hostQueueRead = 0;
        c.hostQueueWrite = static_cast<uint32_t> (hostPrime);
        std::fill_n (c.hostQueue.begin(), hostPrime, 0.0f);
    }
    resetQueues();
}

void DenoiseEngine::release()
{
    for (auto& initial : initialState)
        initial.clear();
    livetrack_destroy_pair (stereoWork);
    stereoWork = nullptr;
    for (auto& c : channels)
        for (auto*& st : c.states)
        {
            if (st != nullptr)
                rnnoise_destroy (st);
            st = nullptr;
        }
    prepared = false;
}

int DenoiseEngine::getLatencySamples (int retroBlocks, bool gateEnabled) const
{
    // Retroactive grace belongs to the gate stage: with the gate off it
    // adds no delay (process() forces the queue depth to zero to match).
    retroBlocks = gateEnabled ? std::min (kMaxRetroBlocks, std::max (0, retroBlocks)) : 0;
    const double engine48 = kBaseLatency48k + retroBlocks * kFrameSize;
    if (! resampled)
        return static_cast<int> (engine48);

    // Engine delay scaled to the host rate, plus both resamplers'
    // kHalfLength-sample delays (64 host samples in, 64 48-kHz samples
    // out), plus the host queue priming.
    const double ratio = hostRate / 48000.0;
    const double resamplerDelay = SincResampler::kHalfLength * (1.0 + ratio);
    return static_cast<int> (std::llround (engine48 * ratio + resamplerDelay)) + hostPrime;
}

int DenoiseEngine::getBufferedOutputSamples() const noexcept
{
    // Channels share frame boundaries. Changing the retro queue cannot
    // remove the partial output frame, the resampler tail or host FIFO.
    const auto& c = channels[0];
    const auto pending = static_cast<int> (c.outputWrite - c.outputRead);
    if (! resampled)
        return pending;

    const auto queued = static_cast<int> (c.hostQueueWrite - c.hostQueueRead);
    return queued + static_cast<int> (std::ceil ((pending + SincResampler::kTaps) * hostRate / 48000.0));
}

void DenoiseEngine::setRetroBlocks (int retroBlocks)
{
    retroBlocks = std::min (kMaxRetroBlocks, std::max (0, retroBlocks));
    if (retroBlocks < currentRetroBlocks)
    {
        // Latency shrinks: drop the oldest queued frames so the output
        // actually moves earlier instead of the queue staying deep.
        const size_t drop = std::min (queueSize,
                                      static_cast<size_t> (currentRetroBlocks - retroBlocks));
        queueHead = (queueHead + drop) % frameQueue.size();
        queueSize -= drop;
    }
    else if (retroBlocks > currentRetroBlocks)
    {
        // Latency grows: insert silent frames at the front of the queue.
        // They render first, keeping the output FIFO level (and thus the
        // exact latency) independent of the host block size.
        const size_t add = static_cast<size_t> (retroBlocks - currentRetroBlocks);
        queueHead = (queueHead + frameQueue.size() - add) % frameQueue.size();
        for (size_t i = 0; i < add; ++i)
        {
            Frame& frame = frameQueue[(queueHead + i) % frameQueue.size()];
            std::memset (frame.wet, 0, sizeof (frame.wet));
            std::memset (frame.dry, 0, sizeof (frame.dry));
            frame.muted = true;
        }
        queueSize += add;
    }
    currentRetroBlocks = retroBlocks;
}

void DenoiseEngine::processFrame (const EngineParams& params)
{
    // IMPORTANT: RNNoise was trained on int16 audio; samples must be
    // scaled to [-32767, +32767] or it treats everything as near-silence.
    constexpr float kScale = 32767.0f;
    constexpr float kInvScale = 1.0f / 32767.0f;

    Frame& frame = frameQueue[(queueHead + queueSize) % frameQueue.size()];
    ++queueSize;

    // Switch only at a complete input frame. Do not abandon a partial block
    // or play the old overlap-add samples of a previously selected model.
    // process() has checked the requested model for the whole bus.
    const int wanted = params.modelIndex;
    if (wanted != currentModel)
    {
        if (frameIndex != 0)
        {
            initialSilenceMask = 0;
            for (int ch = 0; ch < (sharedHistory ? 1 : numChannels); ++ch)
                livetrack_continue_stream (channels[ch].states[wanted], channels[ch].states[currentModel]);
        }
        currentModel = wanted;
    }

    // A mono microphone is often delivered as two identical channels. Share
    // inference only while every input frame has matched exactly.
    // Fork BEFORE processing the first different frame, even for one sample.
    if (sharedHistory && std::memcmp (channels[0].inputFifo, channels[1].inputFifo,
                               sizeof (channels[0].inputFifo)) != 0)
    {
        // Pinned RNNoise v0.2 stores its mutable history inline. Both states
        // already reference the same read-only model. Recheck this on upgrades.
        std::memcpy (channels[1].states[currentModel], channels[0].states[currentModel],
                     static_cast<size_t> (rnnoise_get_size()));
        sharedHistory = false;
    }

    const int streams = sharedHistory ? 1 : numChannels;
    if (initialSilenceMask != 0)
    {
        // Track both inputs, including a silent side that may be connected
        // later. Even one nonzero sample retires its bit until a host reset.
        static constexpr float silence[kFrameSize] = {};
        for (int ch = 0; ch < numChannels; ++ch)
            if ((initialSilenceMask & (1 << ch)) != 0
                && std::memcmp (channels[ch].inputFifo, silence, sizeof (silence)) != 0)
                initialSilenceMask &= ~(1 << ch);
    }
    // This queue slot is free. Use its two dry buffers for the scaled
    // inputs until we fill them from the time-aligned history below.
    auto& input = frame.dry;
    for (int ch = 0; ch < streams; ++ch)
        for (int j = 0; j < kFrameSize; ++j)
            input[ch][j] = channels[ch].inputFifo[j] * kScale;

    float maxVad = 0.0f;
    if (streams == 2 && currentModel == 1 && initialSilenceMask == 0)
        maxVad = livetrack_process_pair (stereoWork, channels[0].states[1], channels[1].states[1],
                                         frame.wet[0], frame.wet[1], input[0], input[1]);
    else
        for (int ch = 0; ch < streams; ++ch)
        {
            if ((initialSilenceMask & (1 << ch)) != 0)
                std::memset (frame.wet[ch], 0, sizeof (frame.wet[ch]));
            else
                maxVad = std::max (maxVad, rnnoise_process_frame (channels[ch].states[currentModel],
                                                                  frame.wet[ch], input[ch]));
        }

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = channels[ch];
        if (ch == 1 && sharedHistory)
            std::copy_n (frame.wet[0], kFrameSize, frame.wet[1]);
        else
            for (int j = 0; j < kFrameSize; ++j)
                frame.wet[ch][j] *= kInvScale;

        // Time-aligned dry: the wet frame corresponds to input from two
        // frames ago (RNNoise lookahead).
        const uint64_t frameStart = c.dryWritten - kFrameSize;
        const auto histMask = static_cast<uint64_t> (c.dryHistory.size() - 1);
        for (int j = 0; j < kFrameSize; ++j)
            frame.dry[ch][j] = frameStart >= kAlgorithmDelay
                ? c.dryHistory[(frameStart - kAlgorithmDelay + static_cast<uint64_t> (j)) & histMask]
                : 0.0f;
    }
    for (int ch = numChannels; ch < 2; ++ch)
    {
        std::memset (frame.wet[ch], 0, sizeof (frame.wet[ch]));
        std::memset (frame.dry[ch], 0, sizeof (frame.dry[ch]));
    }

    if (! params.vadGateEnabled)
    {
        // Gate stage bypassed: threshold/grace must not influence the
        // output at all, so no gate decision is taken for this frame.
        frame.muted = false;
        ++frameIndex;
        return;
    }

    // Linked gate decision for all channels.
    const float threshold = std::min (params.vadThreshold, 0.99f); // VAD never quite reaches 1
    const int graceBlocks = std::max (params.graceBlocks, kMinGraceBlocks);

    if (maxVad >= threshold)
    {
        lastVoiceFrame = frameIndex;
        hasVoiceFrame = true;
        frame.muted = false;

        // Retroactive grace: unmute queued frames within the window so
        // the onset that led into this detection is not chopped.
        const size_t back = std::min (static_cast<size_t> (currentRetroBlocks), queueSize - 1);
        for (size_t i = 1; i <= back; ++i)
            frameQueue[(queueHead + queueSize - 1 - i) % frameQueue.size()].muted = false;
    }
    else
    {
        const bool inGrace = hasVoiceFrame
            && (frameIndex - lastVoiceFrame) <= static_cast<uint64_t> (graceBlocks);
        frame.muted = ! inGrace;
    }

    ++frameIndex;
}

void DenoiseEngine::renderFrame (const Frame& frame, const EngineParams& params)
{
    // Gate stage sits after Mix. With the gate disabled the target is
    // unity, so toggling it off ramps the gain back up over the configured
    // attack instead of clicking; in steady state it is exactly the
    // denoised/mixed signal, unmuted.
    const float floorGain = std::min (1.0f, std::max (0.0f, params.gateFloorGain));
    // Only the first rendered frame knows the host's actual preset. Seed the
    // smoothers once, including when the retro queue delays that first frame.
    // Later automation and gate toggles retain their previous ramps.
    if (! levelsInitialized)
    {
        gateGain = params.vadGateEnabled ? floorGain : 1.0f;
        mixSmoothed = params.mix;
        levelsInitialized = true;
    }

    const float targetGate = (params.vadGateEnabled && frame.muted) ? floorGain : 1.0f;
    // One-pole smoothing coefficients from the attack/release times
    // (0 ms = instant). Recomputed per frame so parameter changes and
    // automation take effect immediately.
    auto smoothingCoeff = [] (float ms) {
        return ms <= 0.0f ? 0.0f
                          : static_cast<float> (std::exp (-1.0 / (48.0 * ms)));
    };
    const float attackCoeff = smoothingCoeff (params.gateAttackMs);
    const float releaseCoeff = smoothingCoeff (params.gateReleaseMs);

    for (int j = 0; j < kFrameSize; ++j)
    {
        const float coeff = targetGate > gateGain ? attackCoeff : releaseCoeff;
        gateGain = coeff * gateGain + (1.0f - coeff) * targetGate;
        mixSmoothed = mixSmooth * mixSmoothed + (1.0f - mixSmooth) * params.mix;
        // Snap the last fraction: in float32 the exponential approach
        // stalls just short of the target, and gate-off / Mix extremes
        // should be exactly unity/dry/wet in steady state.
        if (std::abs (targetGate - gateGain) < 1.0e-4f)
            gateGain = targetGate;
        if (std::abs (params.mix - mixSmoothed) < 1.0e-4f)
            mixSmoothed = params.mix;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& c = channels[ch];
            const float mixed = (frame.dry[ch][j] * (1.0f - mixSmoothed)
                                 + frame.wet[ch][j] * mixSmoothed) * gateGain;
            const auto cap = static_cast<uint32_t> (c.outputFifo.size());
            if (c.outputWrite - c.outputRead < cap)
            {
                c.outputFifo[c.outputWrite & (cap - 1)] = mixed;
                ++c.outputWrite;
            }
        }
    }
}

void DenoiseEngine::process (const float* const* in, float* const* out, int numSamples,
                             const EngineParams& params)
{
    if (numSamples <= 0)
        return;
    if (! isModelReady (params.modelIndex))
    {
        for (int ch = 0; ch < numChannels && ch < 2; ++ch)
            std::fill_n (out[ch], numSamples, 0.0f);
        return;
    }

    // Re-enabling the gate starts from fresh gate history rather than
    // whatever voice/grace state predates the disabled period.
    if (params.vadGateEnabled && ! gateWasEnabled)
        hasVoiceFrame = false;
    gateWasEnabled = params.vadGateEnabled;

    // The retro queue exists only for the gate stage; forcing its depth
    // to zero while the gate is off removes that latency for real, which
    // is what getLatencySamples() reports. setRetroBlocks() drops or
    // inserts queued frames so the change takes effect immediately.
    setRetroBlocks (params.vadGateEnabled ? params.retroBlocks : 0);

    // Attenuation limit: per-band gain floor inside RNNoise (patched
    // rnnoise_set_gain_floor). Applied to both models' states so a
    // model switch keeps the same limit.
    for (auto& c : channels)
        for (auto* st : c.states)
            if (st != nullptr)
                rnnoise_set_gain_floor (st, params.gainFloor);

    // 1) Consume all input into scratch first (in/out may alias).
    int n48 = numSamples;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = channels[ch];
        std::memcpy (c.scratchIn.data(), in[ch], sizeof (float) * static_cast<size_t> (numSamples));
        if (resampled)
            n48 = c.to48k.process (c.scratchIn.data(), numSamples, c.scratch48In.data());
        else
            std::memcpy (c.scratch48In.data(), c.scratchIn.data(),
                         sizeof (float) * static_cast<size_t> (numSamples));
    }

    // 2) 48 kHz core: FIFO -> frames -> retro queue -> render -> drain.
    for (int i = 0; i < n48; ++i)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& c = channels[ch];
            const float sample = c.scratch48In[static_cast<size_t> (i)];
            c.dryHistory[c.dryWritten & (c.dryHistory.size() - 1)] = sample;
            ++c.dryWritten;
            c.inputFifo[inputFifoWrite] = sample;
        }

        if (++inputFifoWrite >= kFrameSize)
        {
            inputFifoWrite = 0;
            processFrame (params);
            while (queueSize > static_cast<size_t> (currentRetroBlocks))
            {
                renderFrame (frameQueue[queueHead], params);
                queueHead = (queueHead + 1) % frameQueue.size();
                --queueSize;
            }
        }
    }

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = channels[ch];
        const auto cap = static_cast<uint32_t> (c.outputFifo.size());
        for (int i = 0; i < n48; ++i)
        {
            if (c.outputWrite - c.outputRead > 0)
            {
                c.scratch48Out[static_cast<size_t> (i)] = c.outputFifo[c.outputRead & (cap - 1)];
                ++c.outputRead;
            }
            else
            {
                c.scratch48Out[static_cast<size_t> (i)] = 0.0f; // priming / retro growth
            }
        }
    }

    // 3) Back to host rate and write out.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = channels[ch];
        if (! resampled)
        {
            std::memcpy (out[ch], c.scratch48Out.data(),
                         sizeof (float) * static_cast<size_t> (numSamples));
            continue;
        }

        const int nHost = c.from48k.process (c.scratch48Out.data(), n48, c.scratchHostOut.data());
        const auto cap = static_cast<uint32_t> (c.hostQueue.size());
        for (int i = 0; i < nHost; ++i)
        {
            if (c.hostQueueWrite - c.hostQueueRead < cap)
            {
                c.hostQueue[c.hostQueueWrite & (cap - 1)] = c.scratchHostOut[static_cast<size_t> (i)];
                ++c.hostQueueWrite;
            }
        }
        for (int i = 0; i < numSamples; ++i)
        {
            if (c.hostQueueWrite - c.hostQueueRead > 0)
            {
                out[ch][i] = c.hostQueue[c.hostQueueRead & (cap - 1)];
                ++c.hostQueueRead;
            }
            else
            {
                out[ch][i] = 0.0f;
            }
        }
    }
}

} // namespace livetrack_rnnoise
