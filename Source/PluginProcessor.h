// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <JuceHeader.h>
#include <atomic>

#include "DenoiseEngine.h"
#include "ChannelRouting.h"

namespace livetrack_rnnoise {

/**
 * LiveTrack RNNoise: RNNoise-based noise suppression retrained for singing and
 * female voices (model selectable against the original RNNoise model).
 *
 * Input -> channel selection -> [resample] -> RNNoise (Attenuation
 * Limit) -> Mix -> [VAD gate] -> channel output -> Startup. The gate is a
 * separate stage that can be switched off for pure noise suppression.
 *
 * Parameters follow the original RNNoise VST plug-in
 * (werman/noise-suppression-for-voice):
 *  - VAD Gate                  on/off, default on (off = no gating;
 *                              threshold/grace/retro then do nothing,
 *                              and retroactive-grace latency is removed)
 *  - VAD Threshold             %, default 60 (~60 for singing/female
 *                              voices; talk-only can raise it towards
 *                              werman's 85-95)
 *  - VAD Grace Period          ms, default 200 (minimum 200 enforced)
 *  - Retroactive VAD Grace     ms, default 0, 10 ms steps, adds latency
 *  - Gate Floor                dB, -60..0, default -20 (not full mute)
 *  - Gate Attack / Release     ms, 0..100 / 0..500, defaults 3 / 20
 *  - Mix                       dry/wet, default 100% wet
 *  - Attenuation Limit         per-band cap, default MAX (unlimited)
 * plus Model (Original / LiveTrack RNNoise), Bypass, Channel Mode,
 * Mono Source, Startup, Startup On Signal and Startup Level. Mono buses stay mono.
 *
 * Unlike the original, non-48 kHz host rates are resampled to 48 kHz
 * internally instead of being unsupported.
 */
class LiveTrackRNNoiseProcessor : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener,
                           private juce::AsyncUpdater
{
public:
    LiveTrackRNNoiseProcessor();
    ~LiveTrackRNNoiseProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void reset() override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int index) override
    {
        return index == 0 ? juce::String ("Default") : juce::String();
    }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }

    // A project can restore the editor appearance on a non-UI thread.
    // This setting is never read in the audio callback or exposed for automation.
    enum class Skin { directPipe = 1, dpwim, liveTrack };
    Skin getEditorSkin() const noexcept { return editorSkin.load (std::memory_order_relaxed); }
    void setEditorSkin (Skin skin);

    enum class PreparationIssue { none, missingModel, unsupportedRate, engineFailure };
    PreparationIssue getPreparationIssue() const noexcept { return preparationIssue.load (std::memory_order_relaxed); }
    bool hasRetrainedModel() const noexcept { return getPreparationIssue() == PreparationIssue::none; }
    // One snapshot for the editor, so it never reads mutable resampler state.
    int getLatencyTenthsMs() const { return latencyTenthsMs.load (std::memory_order_relaxed); }

    bool hasMonoInput() const { return preparedChannels.load (std::memory_order_relaxed) == 1; }

    // Publish the last completed block as a single lock-free snapshot.
    // The UI never inspects the audio thread's mutable detector or envelope.
    struct InputStatus
    {
        ChannelRouting::Activity activity = ChannelRouting::Activity::inactive;
        StartupEnvelope::Phase phase = StartupEnvelope::Phase::stopped;
        StartupEnvelope::Mode startupMode = StartupEnvelope::off;
        // A negative value means host start. Zero is the original first
        // nonzero trigger. Keep this snapshot one lock-free 32-bit word.
        std::int8_t signalLevel = -1;
    };
    InputStatus getInputStatus() const noexcept
    {
        return resetPending.load (std::memory_order_acquire) ? InputStatus{}
                                                            : inputStatus.load (std::memory_order_relaxed);
    }
    bool hasWetMix() const noexcept { return mixParam->load (std::memory_order_relaxed) > 0.0f; }

    // Momentary editor action. It is never stored in a preset or automated.
    void requestStartup() noexcept;
    bool isStartupQueued() const noexcept { return startupQueued.load (std::memory_order_acquire); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void updateLatency();
    int retroBlocksFromParam() const;
    bool gateEnabledFromParam() const;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* vadGateParam = nullptr;
    std::atomic<float>* vadThresholdParam = nullptr;
    std::atomic<float>* graceParam = nullptr;
    std::atomic<float>* retroParam = nullptr;
    std::atomic<float>* gateFloorParam = nullptr;
    std::atomic<float>* gateAttackParam = nullptr;
    std::atomic<float>* gateReleaseParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* attenuationLimitParam = nullptr;
    std::atomic<float>* modelParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;
    std::atomic<float>* channelModeParam = nullptr;
    std::atomic<float>* monoSourceParam = nullptr;
    std::atomic<float>* startupParam = nullptr;
    std::atomic<float>* startupOnSignalParam = nullptr;
    std::atomic<float>* startupLevelParam = nullptr;
    std::atomic<float>* autoLevelParam = nullptr;
    ChannelRouting routing;
    StartupEnvelope startup;
    static_assert (std::atomic<InputStatus>::is_always_lock_free);
    std::atomic<InputStatus> inputStatus { InputStatus{} };
    InputStatus activeInput;
    bool firstAudioBlock = true;
    std::atomic<bool> resetPending { false };
    static_assert (std::atomic<bool>::is_always_lock_free);
    std::atomic<bool> startupQueued { false };
    std::atomic<Skin> editorSkin { Skin::directPipe };
    std::atomic<PreparationIssue> preparationIssue { PreparationIssue::none };
    std::atomic<int> preparedChannels { 0 };

    RNNModel* retrainedModel = nullptr; // from embedded blob, may be nullptr
    DenoiseEngine engine;
    int provisionedBlockSize = 4096;
    bool rateSupported = false;
    std::atomic<int> latencyTenthsMs { -1 };
    juce::AudioBuffer<float> dryScratch; // for bypass, sized in prepareToPlay

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveTrackRNNoiseProcessor)
};

} // namespace livetrack_rnnoise
