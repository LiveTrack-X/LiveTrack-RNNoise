// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#include "PluginEditor.h"

namespace livetrack_rnnoise {

namespace {
void setupSlider (juce::Slider& slider, juce::Label& label, const juce::String& text,
                  juce::Component& parent)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
    parent.addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.attachToComponent (&slider, true);
    parent.addAndMakeVisible (label);
}

/** Parses "v1.2.3" / "1.2" into numeric components. Empty on failure. */
juce::Array<int> parseVersion (juce::String text)
{
    text = text.trim().trimCharactersAtStart ("vV");
    juce::Array<int> parts;
    for (const auto& part : juce::StringArray::fromTokens (text, ".", ""))
    {
        if (part.isEmpty() || ! part.containsOnly ("0123456789"))
            return {};
        parts.add (part.getIntValue());
    }
    return parts;
}

int compareVersions (const juce::Array<int>& a, const juce::Array<int>& b)
{
    for (int i = 0; i < juce::jmax (a.size(), b.size()); ++i)
    {
        const int av = i < a.size() ? a[i] : 0;
        const int bv = i < b.size() ? b[i] : 0;
        if (av != bv)
            return av < bv ? -1 : 1;
    }
    return 0;
}
} // namespace

//==============================================================================
void LiveTrackRNNoiseEditor::UpdateChecker::run()
{
    // Editor opened once -> check once. Everything here is best-effort:
    // no network, a missing release, or a parse failure all end as
    // "could not check" and never affect audio.
    juce::String status = "Update check unavailable";

    const juce::URL url ("https://api.github.com/repos/LiveTrack-X/LiveTrack-RNNoise/releases/latest");
    const auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                             .withExtraHeaders ("User-Agent: LiveTrackRNNoise\r\n"
                                                "Accept: application/vnd.github+json")
                             .withConnectionTimeoutMs (5000);

    if (auto stream = url.createInputStream (options))
    {
        const auto json = juce::JSON::parse (stream->readEntireStreamAsString());
        if (auto* obj = json.getDynamicObject())
        {
            const auto latestTag = obj->getProperty ("tag_name").toString();
            const auto latest = parseVersion (latestTag);
            const auto current = parseVersion (JucePlugin_VersionString);
            if (! latest.isEmpty() && ! current.isEmpty())
            {
                status = compareVersions (latest, current) > 0
                             ? "Update available: " + latestTag
                             : "Up to date";
            }
        }
    }

    if (threadShouldExit())
        return;

    auto safeEditor = editor;
    juce::MessageManager::callAsync ([safeEditor, status] {
        if (auto* e = safeEditor.getComponent())
            e->setUpdateStatus (status);
    });
}

//==============================================================================
LiveTrackRNNoiseEditor::LiveTrackRNNoiseEditor (LiveTrackRNNoiseProcessor& processor)
    : AudioProcessorEditor (&processor), processorRef (processor)
{
    titleLabel.setText ("LiveTrack RNNoise", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (22.0f, juce::Font::bold));
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (titleLabel);

    setupSlider (vadThresholdSlider, vadThresholdLabel, "VAD Threshold", *this);
    setupSlider (graceSlider, graceLabel, "VAD Grace Period", *this);
    setupSlider (retroSlider, retroLabel, "Retroactive Grace", *this);
    setupSlider (mixSlider, mixLabel, "Mix", *this);
    setupSlider (attenuationLimitSlider, attenuationLimitLabel, "Attenuation Limit", *this);

    modelLabel.setText ("Model", juce::dontSendNotification);
    modelLabel.attachToComponent (&modelCombo, true);
    addAndMakeVisible (modelLabel);
    addAndMakeVisible (modelCombo);
    addAndMakeVisible (bypassButton);

    auto& apvts = processorRef.getValueTreeState();
    vadThresholdAttachment = std::make_unique<SliderAttachment> (apvts, "vadThreshold", vadThresholdSlider);
    graceAttachment = std::make_unique<SliderAttachment> (apvts, "vadGracePeriod", graceSlider);
    retroAttachment = std::make_unique<SliderAttachment> (apvts, "vadRetroactiveGracePeriod", retroSlider);
    mixAttachment = std::make_unique<SliderAttachment> (apvts, "mix", mixSlider);
    attenuationLimitAttachment = std::make_unique<SliderAttachment> (apvts, "attenuationLimit", attenuationLimitSlider);
    modelAttachment = std::make_unique<ComboBoxAttachment> (apvts, "model", modelCombo);
    bypassAttachment = std::make_unique<ButtonAttachment> (apvts, "bypass", bypassButton);

    if (! processorRef.hasRetrainedModel())
    {
        // The choice stays in the parameter (presets/automation remain
        // compatible with builds that embed the model) but cannot be
        // picked here, and the engine falls back to Original.
        modelCombo.setItemEnabled (2, false);
        noteLabel.setText ("Retrained LiveTrack RNNoise model not included in this build - Original is used.",
                           juce::dontSendNotification);
    }
    else
    {
        noteLabel.setText ("RNNoise-based suppression, retrained for speech and singing.",
                           juce::dontSendNotification);
    }
    noteLabel.setFont (juce::Font (12.0f));
    noteLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (noteLabel);

    // Version comes from the CMake project version (single source of
    // truth) via JucePlugin_VersionString.
    footerLabel.setText (juce::String ("Created by LiveTrack  |  LiveTrack RNNoise v")
                             + JucePlugin_VersionString,
                         juce::dontSendNotification);
    footerLabel.setFont (juce::Font (12.0f));
    footerLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (footerLabel);

    updateStatusLabel.setText ("Checking for updates...", juce::dontSendNotification);
    updateStatusLabel.setFont (juce::Font (12.0f));
    updateStatusLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    updateStatusLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (updateStatusLabel);

    setSize (480, 416);

    updateChecker.startThread();
}

LiveTrackRNNoiseEditor::~LiveTrackRNNoiseEditor()
{
    updateChecker.signalThreadShouldExit();
    updateChecker.stopThread (6000);
}

void LiveTrackRNNoiseEditor::setUpdateStatus (const juce::String& text)
{
    updateStatusLabel.setText (text, juce::dontSendNotification);
}

void LiveTrackRNNoiseEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void LiveTrackRNNoiseEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    titleLabel.setBounds (area.removeFromTop (32));
    area.removeFromTop (8);

    const int labelWidth = 150;
    const int rowHeight = 36;
    auto sliderRow = [&] (juce::Slider& slider) {
        auto row = area.removeFromTop (rowHeight);
        row.removeFromLeft (labelWidth);
        slider.setBounds (row);
    };
    sliderRow (vadThresholdSlider);
    sliderRow (graceSlider);
    sliderRow (retroSlider);
    sliderRow (mixSlider);
    sliderRow (attenuationLimitSlider);

    auto modelRow = area.removeFromTop (rowHeight);
    modelRow.removeFromLeft (labelWidth);
    modelCombo.setBounds (modelRow.removeFromLeft (180).reduced (0, 4));
    bypassButton.setBounds (modelRow.removeFromLeft (110));

    area.removeFromTop (8);
    noteLabel.setBounds (area.removeFromTop (20));

    auto footer = area.removeFromBottom (20);
    updateStatusLabel.setBounds (footer.removeFromRight (200));
    footerLabel.setBounds (footer);
}

} // namespace livetrack_rnnoise
