// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"

namespace livetrack_rnnoise {

class LiveTrackRNNoiseEditor : public juce::AudioProcessorEditor,
                               private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit LiveTrackRNNoiseEditor (LiveTrackRNNoiseProcessor& processor);
    ~LiveTrackRNNoiseEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    /** One-shot background check of the latest GitHub release. Runs off
        the message/audio threads; any failure just leaves the status as
        "could not check". */
    class UpdateChecker : public juce::Thread
    {
    public:
        explicit UpdateChecker (LiveTrackRNNoiseEditor& editorIn)
            : juce::Thread ("LiveTrack RNNoise update check"), editor (&editorIn) {}
        void run() override;

    private:
        juce::Component::SafePointer<LiveTrackRNNoiseEditor> editor;
    };

    void setUpdateStatus (const juce::String& text);
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    /** Greys out the gate sliders while the VAD gate stage is off. */
    void updateGateControlsEnabled (bool gateEnabled);

    LiveTrackRNNoiseProcessor& processorRef;

    juce::Label titleLabel;
    // Signal-flow grouping: denoising stage first, then the optional
    // VAD gate stage (toggle + threshold/grace/retroactive grace).
    juce::GroupComponent denoiseGroup { {}, "Noise Suppression" };
    juce::GroupComponent gateGroup { {}, "VAD Gate" };
    juce::Label vadThresholdLabel, graceLabel, retroLabel, gateFloorLabel, gateAttackLabel, gateReleaseLabel, mixLabel, attenuationLimitLabel, modelLabel;
    juce::Slider vadThresholdSlider, graceSlider, retroSlider, gateFloorSlider, gateAttackSlider, gateReleaseSlider, mixSlider, attenuationLimitSlider;
    juce::ComboBox modelCombo;
    juce::ToggleButton vadGateButton { "Enabled" };
    juce::ToggleButton bypassButton { "Bypass" };
    juce::Label noteLabel;
    juce::Label footerLabel;       // "Created by LiveTrack · vX.Y.Z"
    juce::Label updateStatusLabel; // update check result

    std::unique_ptr<ButtonAttachment> vadGateAttachment;
    std::unique_ptr<SliderAttachment> vadThresholdAttachment;
    std::unique_ptr<SliderAttachment> graceAttachment;
    std::unique_ptr<SliderAttachment> retroAttachment;
    std::unique_ptr<SliderAttachment> gateFloorAttachment;
    std::unique_ptr<SliderAttachment> gateAttackAttachment;
    std::unique_ptr<SliderAttachment> gateReleaseAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> attenuationLimitAttachment;
    std::unique_ptr<ComboBoxAttachment> modelAttachment;
    std::unique_ptr<ButtonAttachment> bypassAttachment;

    UpdateChecker updateChecker { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveTrackRNNoiseEditor)
};

} // namespace livetrack_rnnoise
