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

    // Groups are added first so they draw behind the controls they frame.
    addAndMakeVisible (denoiseGroup);
    addAndMakeVisible (gateGroup);

    setupSlider (mixSlider, mixLabel, "Mix", *this);
    setupSlider (attenuationLimitSlider, attenuationLimitLabel, "Attenuation Limit", *this);
    setupSlider (vadThresholdSlider, vadThresholdLabel, "VAD Threshold", *this);
    setupSlider (graceSlider, graceLabel, "VAD Grace Period", *this);
    setupSlider (retroSlider, retroLabel, "Retroactive Grace", *this);
    setupSlider (gateFloorSlider, gateFloorLabel, "Gate Floor", *this);
    setupSlider (gateAttackSlider, gateAttackLabel, "Gate Attack", *this);
    setupSlider (gateReleaseSlider, gateReleaseLabel, "Gate Release", *this);

    // Units in the value boxes: threshold/mix are percentages
    // (threshold default 60 %, ~60 for singing/female voices and
    // higher for talk-only), graces are ms.
    vadThresholdSlider.setTextValueSuffix (" %");
    mixSlider.setTextValueSuffix (" %");
    graceSlider.setTextValueSuffix (" ms");
    retroSlider.setTextValueSuffix (" ms");
    gateFloorSlider.setTextValueSuffix (" dB");
    gateAttackSlider.setTextValueSuffix (" ms");
    gateReleaseSlider.setTextValueSuffix (" ms");
    addAndMakeVisible (vadGateButton);

    modelLabel.setText ("Model", juce::dontSendNotification);
    modelLabel.attachToComponent (&modelCombo, true);
    addAndMakeVisible (modelLabel);
    addAndMakeVisible (modelCombo);
    addAndMakeVisible (bypassButton);

    auto& apvts = processorRef.getValueTreeState();

    // ComboBoxAttachment only synchronises the selected index; it does
    // not populate the combo box from an AudioParameterChoice. Add the
    // parameter's choices (IDs are 1-based) before attaching, otherwise
    // the editor shows an empty "(no choices)" menu even though the
    // model parameter itself has a valid default.
    if (auto* modelParameter = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("model")))
        modelCombo.addItemList (modelParameter->choices, 1);
    else
        modelCombo.addItemList ({ "Original", "LiveTrack RNNoise" }, 1);

    vadGateAttachment = std::make_unique<ButtonAttachment> (apvts, "vadGate", vadGateButton);
    vadThresholdAttachment = std::make_unique<SliderAttachment> (apvts, "vadThreshold", vadThresholdSlider);
    graceAttachment = std::make_unique<SliderAttachment> (apvts, "vadGracePeriod", graceSlider);
    retroAttachment = std::make_unique<SliderAttachment> (apvts, "vadRetroactiveGracePeriod", retroSlider);
    gateFloorAttachment = std::make_unique<SliderAttachment> (apvts, "gateFloor", gateFloorSlider);
    gateAttackAttachment = std::make_unique<SliderAttachment> (apvts, "gateAttack", gateAttackSlider);
    gateReleaseAttachment = std::make_unique<SliderAttachment> (apvts, "gateRelease", gateReleaseSlider);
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

    apvts.addParameterListener ("vadGate", this);
    updateGateControlsEnabled (apvts.getRawParameterValue ("vadGate")->load() > 0.5f);

    setSize (480, 504);

    updateChecker.startThread();
}

LiveTrackRNNoiseEditor::~LiveTrackRNNoiseEditor()
{
    processorRef.getValueTreeState().removeParameterListener ("vadGate", this);
    updateChecker.signalThreadShouldExit();
    updateChecker.stopThread (6000);
}

void LiveTrackRNNoiseEditor::setUpdateStatus (const juce::String& text)
{
    updateStatusLabel.setText (text, juce::dontSendNotification);
}

void LiveTrackRNNoiseEditor::parameterChanged (const juce::String&, float newValue)
{
    // May be called from the audio thread (host automation); the visual
    // state update belongs on the message thread.
    const bool gateEnabled = newValue > 0.5f;
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        updateGateControlsEnabled (gateEnabled);
    else
    {
        juce::Component::SafePointer<LiveTrackRNNoiseEditor> safeThis (this);
        juce::MessageManager::callAsync ([safeThis, gateEnabled] {
            if (auto* e = safeThis.getComponent())
                e->updateGateControlsEnabled (gateEnabled);
        });
    }
}

void LiveTrackRNNoiseEditor::updateGateControlsEnabled (bool gateEnabled)
{
    // While the gate stage is off its parameters do nothing, so show
    // them disabled (values are kept for when it is switched back on).
    for (auto* slider : { &vadThresholdSlider, &graceSlider, &retroSlider, &gateFloorSlider, &gateAttackSlider, &gateReleaseSlider })
        slider->setEnabled (gateEnabled);
    for (auto* label : { &vadThresholdLabel, &graceLabel, &retroLabel, &gateFloorLabel, &gateAttackLabel, &gateReleaseLabel })
        label->setAlpha (gateEnabled ? 1.0f : 0.4f);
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
    const int groupHeader = 18;

    // Lays out one group box and returns its inner content area.
    auto groupArea = [&] (juce::GroupComponent& group, int numRows) {
        auto bounds = area.removeFromTop (groupHeader + numRows * rowHeight + 6);
        group.setBounds (bounds);
        bounds.removeFromTop (groupHeader);
        return bounds.reduced (10, 0);
    };
    auto sliderRow = [&] (juce::Rectangle<int>& content, juce::Slider& slider) {
        auto row = content.removeFromTop (rowHeight);
        row.removeFromLeft (labelWidth);
        slider.setBounds (row);
    };

    // Stage 1: noise suppression (always active).
    {
        auto content = groupArea (denoiseGroup, 3);
        auto modelRow = content.removeFromTop (rowHeight);
        modelRow.removeFromLeft (labelWidth);
        modelCombo.setBounds (modelRow.removeFromLeft (180).reduced (0, 4));
        bypassButton.setBounds (modelRow.removeFromLeft (110));
        sliderRow (content, mixSlider);
        sliderRow (content, attenuationLimitSlider);
    }

    area.removeFromTop (8);

    // Stage 2: optional VAD gate. The enable toggle sits in the group
    // header, right-aligned; its sliders grey out while it is off.
    {
        auto gateBounds = area.removeFromTop (groupHeader + 6 * rowHeight + 6);
        gateGroup.setBounds (gateBounds);
        vadGateButton.setBounds (gateBounds.removeFromTop (groupHeader + 2)
                                     .removeFromRight (110).reduced (4, 0));
        auto content = gateBounds.reduced (10, 0);
        sliderRow (content, vadThresholdSlider);
        sliderRow (content, graceSlider);
        sliderRow (content, retroSlider);
        sliderRow (content, gateFloorSlider);
        sliderRow (content, gateAttackSlider);
        sliderRow (content, gateReleaseSlider);
    }

    area.removeFromTop (8);
    noteLabel.setBounds (area.removeFromTop (20));

    auto footer = area.removeFromBottom (20);
    updateStatusLabel.setBounds (footer.removeFromRight (200));
    footerLabel.setBounds (footer);
}

} // namespace livetrack_rnnoise
