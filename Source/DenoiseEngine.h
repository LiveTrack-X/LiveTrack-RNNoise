// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include "RnnoiseStream.h"

#include <cstdint>
#include <vector>

namespace livetrack_rnnoise {

/** Parameters sampled once per audio block by the processor.
    The initialisers support direct engine use. The plug-in supplies every
    field from its parameter layout or the host's saved state.
    The scheme follows the original RNNoise VST plug-in
    (werman/noise-suppression-for-voice, GPL-3.0); this implementation
    was written independently. */
struct EngineParams
{
    bool vadGateEnabled = true; // false = pure denoising; the three VAD
                                // parameters below then have no effect on
                                // the output (including no retro latency)
    float vadThreshold = 0.6f;  // voice probability needed to open the gate (0..1);
                                // default 60 % (werman uses 85 %) so singing /
                                // female voices pass; raise for talk-only use
    int graceBlocks = 20;       // 10 ms blocks the gate stays open after voice (>= 20 enforced)
    int retroBlocks = 0;        // 10 ms blocks of look-back unmuting (0..10), adds latency
    float gateFloorGain = 0.1f; // closed-gate gain floor, linear (0.1 = -20 dB;
                                // parameter range -60..0 dB, so never full mute)
    float gateAttackMs = 5.0f;  // gate opening smoothing (0..100 ms, 0 = instant)
    float gateReleaseMs = 20.0f; // gate closing smoothing (0..500 ms, 0 = instant)
    float mix = 1.0f;           // 0 = dry only, 1 = fully processed
    float gainFloor = 0.0f;     // attenuation limit as linear band-gain floor (0 = unlimited)
    int modelIndex = 0;         // 0 = Original, 1 = LiveTrack RNNoise retrained (if embedded)
};

/**
 * RNNoise denoising for up to two channels, bridged to arbitrary host
 * block sizes and sample rates.
 *
 * Signal flow (denoising and gating are separate stages):
 *    input -> [resample to 48 kHz] -> RNNoise denoising (attenuation
 *    limit applied inside RNNoise as a band-gain floor) -> Mix with
 *    time-aligned dry -> [optional VAD gate stage] -> [resample back]
 *    -> output.
 *  - RNNoise consumes exactly 480 samples (10 ms) per frame, scaled to
 *    the int16 range it was trained on.
 *  - VAD gate stage (only when vadGateEnabled): linked across channels
 *    (max probability wins) so the stereo image does not wander. After
 *    the last voice frame the gate stays open for the grace period
 *    (minimum 200 ms, as in the original), then closes. It acts on the
 *    post-Mix signal, so at Mix < 100 % the dry component is gated too.
 *  - Retroactive grace (gate stage only): processed frames wait in a
 *    queue for the configured number of 10 ms blocks; if voice is
 *    detected, queued muted frames within that window are unmuted,
 *    preserving word/song onsets. This adds exactly that much latency.
 *  - With the gate disabled, none of threshold/grace/retroactive grace
 *    affects the output: the retro queue depth is forced to zero, so
 *    the retroactive-grace latency disappears as well and only pure
 *    denoising (+ Mix / Attenuation Limit) runs. Toggling the gate
 *    therefore changes the total latency whenever retroactive grace
 *    > 0; getLatencySamples() reflects the current state and the
 *    processor re-reports it to the host on every toggle.
 *  - Fixed latency at 48 kHz is 1440 samples (30 ms: one FIFO frame +
 *    RNNoise's two-frame lookahead) plus, gate permitting, the
 *    retroactive grace. The dry signal is delayed by the same amount
 *    so Mix stays time-aligned.
 *
 * Deliberate deviation from the original: the gate does not hard-mute to
 * silence. It closes to an adjustable floor (Gate Floor parameter,
 * -60..0 dB, default -20 dB) with adjustable attack/release smoothing because
 * hard block-wise muting chops singing tails and reverb and can click.
 * See README.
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
    /** Clear the previous stream without allocating or rebuilding the model. */
    void reset() noexcept;
    void release();

    bool isPrepared() const { return prepared; }
    // The constructor probe cannot guarantee success for every active channel.
    bool isModelReady (int index) const noexcept
    {
        return prepared && (index == 0 || (index == 1 && channels[0].states[1] != nullptr
                                          && (numChannels == 1 || channels[1].states[1] != nullptr)));
    }
    double getHostRate() const { return hostRate; }

    /** Total latency in host samples for the given gate state.
        Retroactive grace only counts while the gate is enabled. */
    int getLatencySamples (int retroBlocks, bool gateEnabled) const;

    /** Upper bound in host samples for audio already rendered downstream
        of the lookahead queue. Call on the audio thread before process(). */
    int getBufferedOutputSamples() const noexcept;

    /** in/out are per-channel pointers; in[ch] may alias out[ch].
        numSamples must not exceed the block size given to prepare()
        (the processor chunks larger blocks). */
    void process (const float* const* in, float* const* out, int numSamples,
                  const EngineParams& params);

private:
    static constexpr int kAlgorithmDelay = 960; // RNNoise lookahead, 2 frames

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
        std::vector<float> history; // power-of-two ring plus kTaps-1 mirrored samples
        uint64_t historyMask = 0;
        uint64_t written = 0;       // absolute input samples pushed
        double nextOutPos = 0.0;    // absolute input position of next output

        void prepare (double inRate, double outRate, int maxBlock);
        void reset();
        template <int Count> void render (float* out);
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

    void resetQueues() noexcept;
    void processFrame (const EngineParams& params);
    void renderFrame (const Frame& frame, const EngineParams& params);
    void setRetroBlocks (int retroBlocks);

    bool prepared = false;
    bool resampled = false;
    double hostRate = 48000.0;
    int numChannels = 0;
    int hostPrime = 0;

    Channel channels[2];
    // One silent history per model, shared by both channels at reset.
    std::vector<unsigned char> initialState[2];
    LiveTrackPair* stereoWork = nullptr;
    int currentModel = 0;
    // The audio history follows the stream across model changes. Once the
    // channels differ, equal input alone cannot prove equal history again.
    bool sharedHistory = false;
    // One bit per channel. Only an untouched, stationary state can skip
    // exact digital silence. A pause in an active stream never qualifies.
    int initialSilenceMask = 0;
    bool silentStateIsFixed = false;
    int inputFifoWrite = 0; // shared: channels advance in lockstep

    std::vector<Frame> frameQueue; // ring
    size_t queueHead = 0, queueSize = 0;
    int currentRetroBlocks = 0;

    uint64_t frameIndex = 0;
    uint64_t lastVoiceFrame = 0;
    bool hasVoiceFrame = false;
    bool gateWasEnabled = true; // to reset gate history on re-enable

    bool levelsInitialized = false;
    float gateGain = 1.0f;
    float mixSmoothed = 1.0f;
    float mixSmooth = 0.0f; // set in prepare(); gate coeffs derive from params per frame
};

} // namespace livetrack_rnnoise
