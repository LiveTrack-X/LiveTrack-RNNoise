// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"

namespace livetrack_rnnoise {

class LiveTrackRNNoiseEditor : public juce::AudioProcessorEditor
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

    LiveTrackRNNoiseProcessor& processorRef;

    juce::Label titleLabel;
    juce::Label vadThresholdLabel, graceLabel, retroLabel, mixLabel, attenuationLimitLabel, modelLabel;
    juce::Slider vadThresholdSlider, graceSlider, retroSlider, mixSlider, attenuationLimitSlider;
    juce::ComboBox modelCombo;
    juce::ToggleButton bypassButton { "Bypass" };
    juce::Label noteLabel;
    juce::Label footerLabel;       // "Created by LiveTrack · vX.Y.Z"
    juce::Label updateStatusLabel; // update check result

    std::unique_ptr<SliderAttachment> vadThresholdAttachment;
    std::unique_ptr<SliderAttachment> graceAttachment;
    std::unique_ptr<SliderAttachment> retroAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> attenuationLimitAttachment;
    std::unique_ptr<ComboBoxAttachment> modelAttachment;
    std::unique_ptr<ButtonAttachment> bypassAttachment;

    UpdateChecker updateChecker { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveTrackRNNoiseEditor)
};

} // namespace livetrack_rnnoise
