// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#include "PluginProcessor.h"
#include "RnnoiseStream.h"
#include "PluginEditor.h"

// Generated at build time by cmake/EmbedModel.cmake from
// models/livetrack_rnnoise_model.bin. When no blob is present the header defines
// LIVETRACK_RNNOISE_HAS_MODEL as 0 and the default is Original.
#include "LiveTrackRNNoiseModelData.h"

namespace livetrack_rnnoise {

namespace {
constexpr auto kVadGateId = "vadGate";
constexpr auto kVadThresholdId = "vadThreshold";
constexpr auto kGraceId = "vadGracePeriod";
constexpr auto kRetroId = "vadRetroactiveGracePeriod";
constexpr auto kGateFloorId = "gateFloor";
constexpr auto kGateAttackId = "gateAttack";
constexpr auto kGateReleaseId = "gateRelease";
constexpr auto kMixId = "mix";
constexpr auto kAttenuationLimitId = "attenuationLimit";
constexpr float kAttenuationLimitMaxDb = 40.0f; // slider top = MAX (unlimited)
constexpr auto kModelId = "model";
constexpr auto kBypassId = "bypass";
constexpr auto kChannelModeId = "channelMode";
constexpr auto kMonoSourceId = "monoSource";
constexpr auto kStartupId = "startup";
constexpr auto kStartupOnSignalId = "startupOnSignal";
constexpr auto kStartupLevelId = "startupLevel";
constexpr auto kAutoLevelId = "autoLevel";
constexpr auto kSkinAttribute = "editorSkin";

juce::AudioParameterFloatAttributes percentAttributes()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) {
            return juce::String (juce::roundToInt (v * 100.0f));
        })
        .withValueFromStringFunction ([] (const juce::String& text) {
            const float v = text.getFloatValue();
            return v > 1.0f ? v / 100.0f : v;
        });
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout LiveTrackRNNoiseProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Ranges/defaults follow werman/noise-suppression-for-voice, except
    // the VAD Threshold default: 60 % here vs. werman's 85 %, because
    // this model is tuned to let singing and female voices through the
    // gate (talk-only use can raise it back towards 85-95 %). Grace
    // periods are presented in ms (the original uses 10 ms units).
    // The VAD gate is a separate stage after denoising/Mix and can be
    // switched off entirely (pure noise suppression). It defaults to on
    // so existing presets/sessions keep their previous behaviour; while
    // off, threshold/grace/retroactive grace have no effect.
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { kVadGateId, 1 }, "VAD Gate", true));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kVadThresholdId, 1 }, "VAD Threshold",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.6f,
        percentAttributes()));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kGraceId, 1 }, "VAD Grace Period",
        juce::NormalisableRange<float> (0.0f, 5000.0f, 10.0f), 200.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kRetroId, 1 }, "Retroactive VAD Grace Period",
        juce::NormalisableRange<float> (0.0f, 100.0f, 10.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    // Closed-gate floor: not full silence by default (-20 dB), adjustable
    // from near-mute (-60 dB) to no gating effect (0 dB).
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kGateFloorId, 1 }, "Gate Floor",
        juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f), -20.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    // A short opening ramp protects the start of a quiet word. Keep the
    // closing ramp and lookahead unchanged for live monitoring.
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kGateAttackId, 1 }, "Gate Attack",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 3.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kGateReleaseId, 1 }, "Gate Release",
        juce::NormalisableRange<float> (0.0f, 500.0f, 1.0f), 20.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    // Start fully wet with no per-band attenuation limit. An existing
    // session can restore a dry blend, including 97% Mix for soft speech.
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kMixId, 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f,
        percentAttributes()));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kAttenuationLimitId, 1 }, "Attenuation Limit",
        juce::NormalisableRange<float> (0.0f, kAttenuationLimitMaxDb, 0.5f), kAttenuationLimitMaxDb,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) {
                return v >= kAttenuationLimitMaxDb
                           ? juce::String ("MAX")
                           : juce::String (v, 1) + " dB";
            })
            .withValueFromStringFunction ([] (const juce::String& text) {
                return text.trim().equalsIgnoreCase ("MAX")
                           ? kAttenuationLimitMaxDb
                           : text.getFloatValue();
            })));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { kModelId, 1 }, "Model",
        juce::StringArray { "Original", "LiveTrack RNNoise" },
#if LIVETRACK_RNNOISE_HAS_MODEL
        1
#else
        0
#endif
        ));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { kBypassId, 1 }, "Bypass", false));

    // Append a new version group, keeping all original indices and IDs.
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { kChannelModeId, 2 }, "Channel Mode",
        juce::StringArray { "Stereo", "Mono" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { kMonoSourceId, 2 }, "Mono Source",
        juce::StringArray { "Average", "Auto L/R", "Left only", "Right only" }, ChannelRouting::average));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { kStartupId, 2 }, "Startup",
        juce::StringArray { "Off", "Soft (1 ms)", "Quiet (120 ms)" }, StartupEnvelope::soft));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { kStartupOnSignalId, 3 }, "Startup On Signal", false));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { kStartupLevelId, 4 }, "Startup Level",
        juce::StringArray { "Any", "-84 dB", "-72 dB", "-66 dB" }, StartupEnvelope::any));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { kAutoLevelId, 5 }, "Auto Level",
        juce::StringArray { "-100 dB", "-84 dB", "-72 dB", "-60 dB" }, ChannelRouting::minus100));

    return { params.begin(), params.end() };
}

LiveTrackRNNoiseProcessor::LiveTrackRNNoiseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LiveTrackRNNoiseState", createParameterLayout())
{
    vadGateParam = apvts.getRawParameterValue (kVadGateId);
    vadThresholdParam = apvts.getRawParameterValue (kVadThresholdId);
    graceParam = apvts.getRawParameterValue (kGraceId);
    retroParam = apvts.getRawParameterValue (kRetroId);
    gateFloorParam = apvts.getRawParameterValue (kGateFloorId);
    gateAttackParam = apvts.getRawParameterValue (kGateAttackId);
    gateReleaseParam = apvts.getRawParameterValue (kGateReleaseId);
    mixParam = apvts.getRawParameterValue (kMixId);
    attenuationLimitParam = apvts.getRawParameterValue (kAttenuationLimitId);
    modelParam = apvts.getRawParameterValue (kModelId);
    bypassParam = apvts.getRawParameterValue (kBypassId);
    channelModeParam = apvts.getRawParameterValue (kChannelModeId);
    monoSourceParam = apvts.getRawParameterValue (kMonoSourceId);
    startupParam = apvts.getRawParameterValue (kStartupId);
    startupOnSignalParam = apvts.getRawParameterValue (kStartupOnSignalId);
    startupLevelParam = apvts.getRawParameterValue (kStartupLevelId);
    autoLevelParam = apvts.getRawParameterValue (kAutoLevelId);

#if LIVETRACK_RNNOISE_HAS_MODEL
    // The embedded buffer is static storage, so it stays valid for the
    // model's whole lifetime as rnnoise_model_from_buffer requires.
    retrainedModel = rnnoise_model_from_buffer (kLiveTrackRNNoiseModelData, kLiveTrackRNNoiseModelDataSize);

    // Probe an actual DenoiseState: rnnoise_model_from_buffer only wraps
    // the blob, it does not validate it. At 46b2879 and eda85a8 the blob's
    // 1536-wide dense/vad layers were rejected by the stock v0.2
    // init_rnnoise (384-wide), rnnoise_create returned NULL, and the
    // engine silently fell back to Original while the UI claimed the
    // retrained model was running. If the probe fails, drop the model
    // so hasRetrainedModel() is truthful and the editor disables the
    // choice instead of pretending.
    if (retrainedModel != nullptr)
    {
        if (auto* probe = rnnoise_create (retrainedModel))
        {
            livetrack_prepare_embedded (probe);
            rnnoise_destroy (probe);
        }
        else
        {
            rnnoise_model_free (retrainedModel);
            retrainedModel = nullptr;
        }
    }
#endif

    if (retrainedModel == nullptr)
        preparationIssue.store (PreparationIssue::missingModel, std::memory_order_relaxed);

    // Both affect reported latency: retroactive grace only counts while
    // the gate is on, so toggling the gate must re-report latency too.
    apvts.addParameterListener (kRetroId, this);
    apvts.addParameterListener (kVadGateId, this);
    updateLatency();
}

LiveTrackRNNoiseProcessor::~LiveTrackRNNoiseProcessor()
{
    apvts.removeParameterListener (kRetroId, this);
    apvts.removeParameterListener (kVadGateId, this);
    cancelPendingUpdate();
    engine.release();
    if (retrainedModel != nullptr)
        rnnoise_model_free (retrainedModel);
}

bool LiveTrackRNNoiseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

juce::AudioProcessorParameter* LiveTrackRNNoiseProcessor::getBypassParameter() const
{
    return apvts.getParameter (kBypassId);
}

int LiveTrackRNNoiseProcessor::retroBlocksFromParam() const
{
    return juce::jlimit (0, DenoiseEngine::kMaxRetroBlocks,
                         juce::roundToInt (retroParam->load (std::memory_order_relaxed) / 10.0f));
}

void LiveTrackRNNoiseProcessor::parameterChanged (const juce::String&, float)
{
    // Hosts can change parameters on the audio thread; report latency on
    // the message thread. Note some hosts only re-read latency when the
    // plug-in is re-activated.
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr
        && juce::MessageManager::getInstance()->isThisTheMessageThread())
        updateLatency();
    else
        triggerAsyncUpdate();
}

void LiveTrackRNNoiseProcessor::handleAsyncUpdate()
{
    updateLatency();
}

bool LiveTrackRNNoiseProcessor::gateEnabledFromParam() const
{
    return vadGateParam->load (std::memory_order_relaxed) > 0.5f;
}

void LiveTrackRNNoiseProcessor::updateLatency()
{
    const bool gateEnabled = gateEnabledFromParam();
    const int effectiveRetro = gateEnabled ? retroBlocksFromParam() : 0;
    const int samples = rateSupported ? engine.getLatencySamples (effectiveRetro, gateEnabled)
                                      : DenoiseEngine::kBaseLatency48k
                                            + effectiveRetro * DenoiseEngine::kFrameSize;
    latencyTenthsMs.store (rateSupported ? juce::roundToInt (samples * 10000.0 / engine.getHostRate()) : -1,
                           std::memory_order_relaxed);
    setLatencySamples (samples);
}

void LiveTrackRNNoiseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    inputStatus.store ({}, std::memory_order_relaxed);
    startupQueued.store (false, std::memory_order_relaxed);
    provisionedBlockSize = juce::jmax (4096, samplesPerBlock);
    preparedChannels.store (getTotalNumInputChannels(), std::memory_order_relaxed);
    rateSupported = std::isfinite (sampleRate) && sampleRate >= 8000.0 && sampleRate <= 192000.0;

    if (! rateSupported)
    {
        engine.release();
        preparationIssue.store (PreparationIssue::unsupportedRate, std::memory_order_relaxed);
        latencyTenthsMs.store (-1, std::memory_order_relaxed);
        setLatencySamples (0);
        return;
    }

    engine.prepare (sampleRate, provisionedBlockSize,
                    juce::jmax (1, getTotalNumInputChannels()), retrainedModel);
    const auto issue = ! engine.isPrepared() ? PreparationIssue::engineFailure
                     : ! engine.isModelReady (1) ? PreparationIssue::missingModel
                                                 : PreparationIssue::none;
    preparationIssue.store (issue, std::memory_order_relaxed);
    dryScratch.setSize (2, provisionedBlockSize);
    routing.prepare (sampleRate);
    firstAudioBlock = true;
    resetPending.store (false, std::memory_order_relaxed);
    updateLatency();
}

void LiveTrackRNNoiseProcessor::reset()
{
    // A host can stop and resume processing without another prepareToPlay.
    // Only the audio thread touches the engine and detector histories.
    resetPending.store (true, std::memory_order_release);
    startupQueued.store (false, std::memory_order_relaxed);
}

void LiveTrackRNNoiseProcessor::requestStartup() noexcept
{
    if (getInputStatus().phase != StartupEnvelope::Phase::stopped
        && hasWetMix() && bypassParam->load (std::memory_order_relaxed) <= 0.5f)
        startupQueued.store (true, std::memory_order_release);
}

void LiveTrackRNNoiseProcessor::releaseResources()
{
    engine.release();
    inputStatus.store ({}, std::memory_order_relaxed);
    startupQueued.store (false, std::memory_order_relaxed);
    preparationIssue.store (retrainedModel != nullptr ? PreparationIssue::none : PreparationIssue::missingModel,
                            std::memory_order_relaxed);
    preparedChannels.store (0, std::memory_order_relaxed);
    rateSupported = false;
    latencyTenthsMs.store (-1, std::memory_order_relaxed);
    setLatencySamples (0);
}

void LiveTrackRNNoiseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    const bool bypassed = bypassParam->load (std::memory_order_relaxed) > 0.5f;
    const int model = static_cast<int> (modelParam->load (std::memory_order_relaxed));
    if (! rateSupported || ! engine.isModelReady (model) || numChannels > 2
        || numChannels != preparedChannels.load (std::memory_order_relaxed))
    {
        inputStatus.store ({}, std::memory_order_relaxed);
        startupQueued.store (false, std::memory_order_relaxed);
        // Never substitute another model or expose the input during preparation.
        // Discard any queued sound before processing resumes on a valid choice.
        if (! firstAudioBlock)
            resetPending.store (true, std::memory_order_release);
        if (! bypassed)
            buffer.clear();
        return;
    }

    if (resetPending.load (std::memory_order_acquire))
    {
        resetPending.store (false, std::memory_order_relaxed);
        engine.reset();
        routing.prepare (engine.getHostRate());
        firstAudioBlock = true;
    }

    EngineParams params;
    params.vadGateEnabled = gateEnabledFromParam();
    params.vadThreshold = juce::jlimit (0.0f, 1.0f, vadThresholdParam->load (std::memory_order_relaxed));
    params.graceBlocks = juce::roundToInt (graceParam->load (std::memory_order_relaxed) / 10.0f);
    params.retroBlocks = retroBlocksFromParam();
    params.gateFloorGain = juce::Decibels::decibelsToGain (
        juce::jlimit (-60.0f, 0.0f, gateFloorParam->load (std::memory_order_relaxed)));
    params.gateAttackMs = juce::jlimit (0.0f, 100.0f, gateAttackParam->load (std::memory_order_relaxed));
    params.gateReleaseMs = juce::jlimit (0.0f, 500.0f, gateReleaseParam->load (std::memory_order_relaxed));
    params.mix = juce::jlimit (0.0f, 1.0f, mixParam->load (std::memory_order_relaxed));
    params.modelIndex = model;
    const float limitDb = attenuationLimitParam->load (std::memory_order_relaxed);
    params.gainFloor = limitDb >= kAttenuationLimitMaxDb
                           ? 0.0f // MAX: unlimited attenuation
                           : juce::Decibels::decibelsToGain (-limitDb);

    // A host can send several empty blocks before restoring a preset.
    // Routing follows the raw input. Startup follows the selected input.
    const bool wantMono = numChannels == 2 && channelModeParam->load (std::memory_order_relaxed) > 0.5f;
    routing.setBlockMode (wantMono, static_cast<int> (monoSourceParam->load (std::memory_order_relaxed)),
                          buffer, static_cast<int> (autoLevelParam->load (std::memory_order_relaxed)));
    // Re-arm just the output envelope on a running stream. Leave the model,
    // VAD, delay queues and Auto L/R history untouched. Consume stale clicks
    // even if Bypass or Mix has changed since the editor requested a start.
    const bool requested = isStartupQueued() && startupQueued.exchange (false, std::memory_order_acquire);
    const bool startNow = firstAudioBlock || (requested && ! bypassed && params.mix > 0.0f);
    if (startNow || startup.beforeSignal())
    {
        const auto value = static_cast<int> (startupParam->load (std::memory_order_relaxed));
        const auto mode = static_cast<StartupEnvelope::Mode> (value);
        const bool onSignal = startupOnSignalParam->load (std::memory_order_relaxed) > 0.5f;
        const int level = onSignal ? static_cast<int> (startupLevelParam->load (std::memory_order_relaxed)) : -1;
        if (startNow || mode != activeInput.startupMode || level != activeInput.signalLevel)
        {
            // The latency notification to the host may still be queued.
            const int delay = engine.getLatencySamples (params.retroBlocks, params.vadGateEnabled);
            if (startNow)
                startup.start (mode, delay, engine.getHostRate(), onSignal, level);
            else
                startup.restore (mode, delay, engine.getHostRate(), onSignal, level);
            activeInput.startupMode = mode;
            activeInput.signalLevel = static_cast<std::int8_t> (level);
            firstAudioBlock = false;
        }
    }

    if (startup.trackingLatency())
        startup.updateLatency (engine.getLatencySamples (params.retroBlocks, params.vadGateEnabled),
                               engine.getBufferedOutputSamples());

    // The engine keeps running while bypassed so its state and FIFO
    // alignment stay warm; only the audible output switches to dry.
    for (int offset = 0; offset < numSamples; offset += provisionedBlockSize)
    {
        const int chunk = juce::jmin (provisionedBlockSize, numSamples - offset);

        if (bypassed)
            for (int ch = 0; ch < numChannels; ++ch)
                dryScratch.copyFrom (ch, 0, buffer, ch, offset, chunk);

        const float* inPtrs[2] = { nullptr, nullptr };
        float* outPtrs[2] = { nullptr, nullptr };
        for (int ch = 0; ch < numChannels; ++ch)
            inPtrs[ch] = outPtrs[ch] = buffer.getWritePointer (ch) + offset;

        const auto startRamp = routing.currentRamp();
        if (routing.active())
            routing.foldInput (outPtrs[0], outPtrs[1], chunk);

        const int prefix = startup.beforeSignal()
            ? startup.leadingSilence (inPtrs, numChannels, chunk,
                                      engine.getLatencySamples (params.retroBlocks, params.vadGateEnabled))
            : 0;
        engine.process (inPtrs, outPtrs, chunk, params);

        if (routing.active() && ! bypassed)
            ChannelRouting::foldOutput (outPtrs[0], outPtrs[1], chunk, startRamp);

        startup.apply (outPtrs, numChannels, chunk, ! bypassed && params.mix > 0.0f, prefix);

        if (bypassed)
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.copyFrom (ch, offset, dryScratch, ch, 0, chunk);
    }

    activeInput.activity = wantMono ? routing.autoActivity() : ChannelRouting::Activity::inactive;
    activeInput.phase = startup.phase();
    inputStatus.store (activeInput, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* LiveTrackRNNoiseProcessor::createEditor()
{
    return new LiveTrackRNNoiseEditor (*this);
}

void LiveTrackRNNoiseProcessor::setEditorSkin (Skin skin)
{
    if (editorSkin.exchange (skin, std::memory_order_relaxed) != skin)
        updateHostDisplay (ChangeDetails{}.withNonParameterStateChanged (true));
}

void LiveTrackRNNoiseProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
    {
        // Omit the default to keep unmodified V1 presets byte-compatible.
        const auto skin = getEditorSkin();
        if (skin != Skin::directPipe)
            xml->setAttribute (kSkinAttribute, skin == Skin::dpwim ? "dpwim" : "livetrack");
        copyXmlToBinary (*xml, destData);
    }
}

void LiveTrackRNNoiseProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto name = xml->getStringAttribute (kSkinAttribute);
            const auto skin = name == "dpwim" ? Skin::dpwim
                            : name == "livetrack" ? Skin::liveTrack : Skin::directPipe;
            xml->removeAttribute (kSkinAttribute);
            auto restored = juce::ValueTree::fromXml (*xml);
            // Older sessions always preserved stereo. Restore explicitly
            // even when the same instance was previously running in Mono.
            const auto supplyMissing = [&restored] (const char* id, float value) {
                if (! restored.getChildWithProperty ("id", id).isValid())
                {
                    juce::ValueTree option ("PARAM");
                    option.setProperty ("id", id, nullptr);
                    option.setProperty ("value", value, nullptr);
                    restored.appendChild (option, nullptr);
                }
            };
            supplyMissing (kChannelModeId, 0.0f);
            supplyMissing (kMonoSourceId, ChannelRouting::average);
            supplyMissing (kStartupId, StartupEnvelope::soft);
            supplyMissing (kStartupOnSignalId, 0.0f);
            supplyMissing (kStartupLevelId, StartupEnvelope::any);
            supplyMissing (kAutoLevelId, ChannelRouting::minus100);
            apvts.replaceState (restored);
            editorSkin.store (skin, std::memory_order_relaxed);
        }
}

} // namespace livetrack_rnnoise

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new livetrack_rnnoise::LiveTrackRNNoiseProcessor();
}
