// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <rnnoise.h>

#include <cstdint>
#include <vector>

namespace livetrack_rnnoise {

/** Parameters sampled once per audio block by the processor.
    The scheme follows the original RNNoise VST plug-in
    (werman/noise-suppression-for-voice, GPL-3.0); this implementation
    was written independently. */
struct EngineParams
{
    float vadThreshold = 0.85f; // voice probability needed to open the gate (0..1)
    int graceBlocks = 20;       // 10 ms blocks the gate stays open after voice (>= 20 enforced)
    int retroBlocks = 0;        // 10 ms blocks of look-back unmuting (0..10), adds latency
    float mix = 1.0f;           // 0 = dry only, 1 = fully processed
    float gainFloor = 0.0f;     // attenuation limit as linear band-gain floor (0 = unlimited)
    int modelIndex = 0;         // 0 = Original, 1 = LiveTrack RNNoise retrained (if embedded)
};

/**
 * RNNoise denoising for up to two channels, bridged to arbitrary host
 * block sizes and sample rates.
 *
 * Core (48 kHz, following the werman plug-in's method):
 *  - RNNoise consumes exactly 480 samples (10 ms) per frame, scaled to
 *    the int16 range it was trained on.
 *  - VAD gate is linked across channels (max probability wins) so the
 *    stereo image does not wander. After the last voice frame the gate
 *    stays open for the grace period (minimum 200 ms, as in the
 *    original), then closes.
 *  - Retroactive grace: processed frames wait in a queue for the
 *    configured number of 10 ms blocks; if voice is detected, queued
 *    muted frames within that window are unmuted, preserving word/song
 *    onsets. This adds exactly that much latency.
 *  - Fixed latency at 48 kHz is 1440 samples (30 ms: one FIFO frame +
 *    RNNoise's two-frame lookahead) plus the retroactive grace. The dry
 *    signal is delayed by the same amount so Mix stays time-aligned.
 *
 * Deliberate deviation from the original: the gate does not hard-mute to
 * silence. It closes to a fixed -20 dB floor with attack/release
 * smoothing, because hard block-wise muting chops singing tails and
 * reverb and can click. See README.
 *
 * Sample rates: unlike the original (48 kHz only), non-48 kHz host rates
 * (8-192 kHz) are converted to 48 kHz and back with Blackman-windowed
 * sinc resamplers, following DirectPipe's built-in noise removal design.
 * Gate timing always runs at 48 kHz; the resamplers add a small extra
 * delay that is included in the reported latency.
 *
 * Both models' DenoiseStates are created up front (when the singing
 * model is embedded) so switching models never allocates on the audio
 * thread.
 */
class DenoiseEngine
{
public:
    static constexpr int kFrameSize = 480;
    static constexpr int kMaxRetroBlocks = 10;
    static constexpr int kMinGraceBlocks = 20;
    static constexpr int kBaseLatency48k = 1440; // 30 ms

    DenoiseEngine() = default;
    ~DenoiseEngine();

    DenoiseEngine (const DenoiseEngine&) = delete;
    DenoiseEngine& operator= (const DenoiseEngine&) = delete;

    /** retrainedModel may be nullptr (not embedded in this build) and must
        outlive the engine. */
    void prepare (double hostSampleRate, int maxBlockSize, int numChannels, RNNModel* retrainedModel);
    void release();

    bool isPrepared() const { return prepared; }

    /** Total latency in host samples for the given retroactive grace. */
    int getLatencySamples (int retroBlocks) const;

    /** in/out are per-channel pointers; in[ch] may alias out[ch].
        numSamples must not exceed the block size given to prepare()
        (the processor chunks larger blocks). */
    void process (const float* const* in, float* const* out, int numSamples,
                  const EngineParams& params);

private:
    static constexpr int kAlgorithmDelay = 960; // RNNoise lookahead, 2 frames
    static constexpr float kGateFloorGain = 0.1f; // -20 dB

    /** Streaming Blackman-windowed sinc resampler. prepare() allocates;
        process() never does. Output is delayed by kHalfLength input
        samples. */
    struct SincResampler
    {
        static constexpr int kHalfLength = 64;
        static constexpr int kTaps = kHalfLength * 2;
        static constexpr int kPhases = 256;

        double step = 1.0;          // input samples per output sample
        std::vector<float> coeffs;  // (kPhases+1) x kTaps
        std::vector<float> history; // ring, power-of-two capacity
        uint64_t written = 0;       // absolute input samples pushed
        double nextOutPos = 0.0;    // absolute input position of next output

        void prepare (double inRate, double outRate, int maxBlock);
        void reset();
        int process (const float* in, int n, float* out);
    };

    struct Channel
    {
        DenoiseState* states[2] = { nullptr, nullptr }; // [Original, LiveTrack RNNoise]
        SincResampler to48k, from48k;
        std::vector<float> scratchIn;   // host block copy (alias safety)
        std::vector<float> scratch48In;
        std::vector<float> scratch48Out;
        std::vector<float> scratchHostOut;
        float inputFifo[kFrameSize] = {};
        std::vector<float> dryHistory;  // ring of recent 48 kHz input
        uint64_t dryWritten = 0;
        std::vector<float> outputFifo;  // ring at 48 kHz, primed 1 frame
        uint32_t outputRead = 0, outputWrite = 0;
        std::vector<float> hostQueue;   // ring at host rate (resampled path)
        uint32_t hostQueueRead = 0, hostQueueWrite = 0;
    };

    struct Frame
    {
        float wet[2][kFrameSize];
        float dry[2][kFrameSize];
        bool muted = true;
    };

    void processFrame (const EngineParams& params);
    void renderFrame (const Frame& frame, const EngineParams& params);
    void setRetroBlocks (int retroBlocks);

    bool prepared = false;
    bool resampled = false;
    double hostRate = 48000.0;
    int numChannels = 0;
    int hostPrime = 0;

    Channel channels[2];
    int currentModel = 0;
    int inputFifoWrite = 0; // shared: channels advance in lockstep

    std::vector<Frame> frameQueue; // ring
    size_t queueHead = 0, queueSize = 0;
    int currentRetroBlocks = 0;

    uint64_t frameIndex = 0;
    uint64_t lastVoiceFrame = 0;
    bool hasVoiceFrame = false;

    float gateGain = kGateFloorGain;
    float mixSmoothed = 1.0f;
    float gateAttack = 0.0f, gateRelease = 0.0f, mixSmooth = 0.0f; // set in prepare()
};

} // namespace livetrack_rnnoise
