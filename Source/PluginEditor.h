// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"

namespace livetrack_rnnoise {

class LiveTrackRNNoiseEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LiveTrackRNNoiseEditor (LiveTrackRNNoiseProcessor& processor);
    ~LiveTrackRNNoiseEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    using ParameterState = juce::AudioProcessorValueTreeState;

    class Panel : public juce::Component
    {
    public:
        Panel (const char* title, const char* id);
        void paint (juce::Graphics& g) override;
        void resized() override;

    private:
        juce::Label heading;
    };

    class SliderField : public juce::Component
    {
    public:
        SliderField (ParameterState&, const char* id, const char* title, const char* help);
        void resized() override;

    private:
        juce::Label caption;
        juce::Slider slider;
        std::unique_ptr<ParameterState::SliderAttachment> attachment;
    };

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
    void updateGateControls (bool enabled);
    void refreshChannelControls();
    void layoutSourceControls();
    void layoutStartupControls();
    void refreshPreparationNotice();
    void timerCallback() override;

    juce::LookAndFeel_V4 theme;
    juce::TooltipWindow tooltips { this };
    juce::Label titleLabel, latencyLabel, noteLabel, footerLabel, updateStatusLabel;
    int displayedLatency = -2;
    juce::ToggleButton bypassButton { "Bypass" };
    Panel denoisePanel { "Noise Suppression", "noiseSuppressionPanel" };
    Panel gatePanel { "VAD Gate", "vadGatePanel" };
    juce::Component modelField, gateControls, channelField, sourceField, startupField;
    juce::Label modelLabel, channelLabel, modeLabel, sourceLabel, autoLabel, startupLabel;
    juce::TextButton monoButton { "Mono" }, stereoButton { "Stereo" };
    juce::TextButton rearmButton { "Re-arm" };
    juce::ComboBox modelCombo, sourceCombo, autoCombo, startupCombo, levelCombo;
    juce::ToggleButton onSignalButton { "On signal" };
    juce::ToggleButton vadGateButton { "Enabled" };

    SliderField mix, attenuationLimit;
    SliderField threshold, grace, gateFloor, attack, release, retro;

    std::unique_ptr<ParameterState::ComboBoxAttachment> modelAttachment, sourceAttachment, autoAttachment,
                                                          startupAttachment, levelAttachment;
    std::unique_ptr<ParameterState::ButtonAttachment> bypassAttachment, onSignalAttachment;
    std::unique_ptr<juce::ParameterAttachment> gateAttachment, channelAttachment;

    UpdateChecker updateChecker { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveTrackRNNoiseEditor)
};

} // namespace livetrack_rnnoise
