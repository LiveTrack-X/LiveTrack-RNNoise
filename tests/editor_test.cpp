// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
//
// Editor, parameter defaults and saved session regression tests.
// JUCE's ComboBoxAttachment
// synchronises the selected index but does not populate the combo box,
// so the editor must add the AudioParameterChoice items itself. The
// withdrawn build 46b2879 showed "(no choices)" because of this.
// Build with -DLIVETRACK_RNNOISE_BUILD_TESTS=ON; on headless Linux run
// under xvfb-run (the CI workflow does).
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>

using namespace livetrack_rnnoise;

namespace {
int failures = 0;

void check (bool ok, const char* name, const juce::String& detail = {})
{
    std::printf ("[%s] %s%s%s\n", ok ? "PASS" : "FAIL", name,
                 detail.isEmpty() ? "" : " (", detail.isEmpty() ? "" : (detail + ")").toRawUTF8());
    if (! ok)
        ++failures;
}

juce::ComboBox* findComboBox (juce::Component& component)
{
    if (auto* combo = dynamic_cast<juce::ComboBox*> (&component))
        return combo;

    for (auto* child : component.getChildren())
        if (auto* combo = findComboBox (*child))
            return combo;

    return nullptr;
}
juce::Component* findControl (juce::Component& component, juce::StringRef id)
{
    if (component.getComponentID() == id)
        return &component;

    for (auto* child : component.getChildren())
        if (auto* control = findControl (*child, id))
            return control;

    return nullptr;
}

void checkDefaultsAndRestore (LiveTrackRNNoiseProcessor& processor, juce::Component& editor)
{
    // Expected values are in the processor's native units (before host normalisation).
    struct Setting { const char* id; float initial; float previous; };
    constexpr Setting settings[] {
        { "mix", 1.0f, 1.0f },
        { "attenuationLimit", 40.0f, 15.0f },
        { "vadThreshold", 0.6f, 0.6f },
        { "vadGracePeriod", 200.0f, 200.0f },
        { "vadRetroactiveGracePeriod", 0.0f, 0.0f },
        { "gateFloor", -20.0f, -20.0f },
        { "gateAttack", 3.0f, 5.0f },
        { "gateRelease", 20.0f, 20.0f }
    };
    const auto close = [] (double a, double b) { return std::abs (a - b) < 0.0001; };
    auto& state = processor.getValueTreeState();
    juce::MemoryBlock fresh, previous;
    processor.getStateInformation (fresh);
    for (const auto& s : settings)
    {
        auto* param = state.getParameter (s.id);
        auto* slider = dynamic_cast<juce::Slider*> (findControl (editor, s.id));
        if (param == nullptr || slider == nullptr)
        {
            check (false, "missing parameter or slider", s.id);
            return;
        }
        check (close (param->convertFrom0to1 (param->getDefaultValue()), s.initial)
                   && close (state.getRawParameterValue (s.id)->load(), s.initial)
                   && close (slider->getValue(), s.initial),
               "host, processor and slider agree on the initial value", s.id);
        check (slider->getTooltip().isNotEmpty() && slider->getDescription() == slider->getTooltip(),
               "slider help is available to mouse and accessibility clients", s.id);
        check (slider->isDoubleClickReturnEnabled()
                   && close (slider->getDoubleClickReturnValue(), s.initial),
               "double-click returns to the initial value", s.id);
        param->setValueNotifyingHost (param->convertTo0to1 (s.previous));
    }
    processor.getStateInformation (previous);
    processor.setStateInformation (fresh.getData(), static_cast<int> (fresh.getSize()));
    LiveTrackRNNoiseProcessor restored;
    restored.setStateInformation (previous.getData(), static_cast<int> (previous.getSize()));
    for (const auto& s : settings)
    {
        check (close (state.getRawParameterValue (s.id)->load(), s.initial),
               "current settings round-trip", s.id);
        check (close (restored.getValueTreeState().getRawParameterValue (s.id)->load(), s.previous),
               "saved v0.0.3 values survive loading into a new instance", s.id);
    }

    auto* mix = state.getParameter ("mix");
    auto* limit = state.getParameter ("attenuationLimit");
    if (! mix || ! limit)
        return;
    check (limit->getCurrentValueAsText() == "MAX"
               && close (limit->getValueForText ("MAX"), 1.0)
               && close (limit->getValueForText ("30 dB"), 0.75),
           "MAX is the existing top value and accepts the old dB scale");

    // Test the previous V1 defaults and the softer voice blend independently.
    for (const auto& values : { std::pair<float, float> { 0.95f, 30.0f }, { 0.97f, 40.0f } })
    {
        mix->setValueNotifyingHost (mix->convertTo0to1 (values.first));
        limit->setValueNotifyingHost (limit->convertTo0to1 (values.second));
        juce::MemoryBlock saved;
        processor.getStateInformation (saved);
        restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
        auto& loaded = restored.getValueTreeState();
        check (close (loaded.getRawParameterValue ("mix")->load(), values.first)
                   && close (loaded.getRawParameterValue ("attenuationLimit")->load(), values.second),
               "saved Mix and per-band limit survive the change of defaults",
               juce::String (values.first * 100, 0) + "%");
    }
    processor.setStateInformation (fresh.getData(), static_cast<int> (fresh.getSize()));
}

} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    LiveTrackRNNoiseProcessor processor;
    check (processor.getLatencyTenthsMs() < 0, "no measured rate before preparation");
    processor.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    check (editor != nullptr, "editor created");
    if (editor == nullptr)
        return 1;

    checkDefaultsAndRestore (processor, *editor);

    auto* latency = dynamic_cast<juce::Label*> (findControl (*editor, "reportedLatency"));
    auto* bypass = dynamic_cast<juce::ToggleButton*> (findControl (*editor, "bypass"));
    check (latency != nullptr && latency->getText() == "Latency 30.0 ms"
               && latency->getTooltip().isNotEmpty() && processor.getLatencySamples() == 1440,
           "active 48 kHz latency shown");
    check (bypass != nullptr && bypass->getTooltip().isNotEmpty()
               && latency != nullptr && ! latency->getBounds().intersects (bypass->getBounds()),
           "bypass help and independent latency readout");

    auto* combo = findComboBox (*editor);
    check (combo != nullptr, "model combo box present");
    if (combo == nullptr)
        return 1;

    check (combo->getTooltip().isNotEmpty(), "model selector explains both models");
    check (combo->getNumItems() == 2, "model combo has two choices",
           juce::String (combo->getNumItems()));
    check (combo->getItemText (0) == "Original", "first choice is Original",
           combo->getItemText (0));
    check (combo->getItemText (1) == "LiveTrack RNNoise",
           "second choice is LiveTrack RNNoise", combo->getItemText (1));

    // The retrained model blob ships in this repository, so it must
    // actually load (hasRetrainedModel() probes rnnoise_create, it is
    // not just "blob present") and be the default selection. In
    // the withdrawn builds 46b2879 and eda85a8 the blob was rejected by the stock init and the
    // engine silently ran Original; this check would have caught it.
    check (processor.hasRetrainedModel(),
           "retrained model loads (state creation succeeds)");
    const int expectedIndex = 1;
    auto* modelValue = processor.getValueTreeState().getRawParameterValue ("model");
    check (combo->getSelectedItemIndex() == expectedIndex,
           "default model selection is shown",
           combo->getText());
    check (modelValue != nullptr
               && static_cast<int> (modelValue->load()) == expectedIndex,
           "default model parameter matches selection",
           modelValue != nullptr ? juce::String (modelValue->load()) : "null");

    // Switching in the UI must drive the parameter both ways.
    combo->setSelectedItemIndex (0, juce::sendNotificationSync);
    check (static_cast<int> (modelValue->load()) == 0,
           "selecting Original updates parameter",
           juce::String (modelValue->load()));
    combo->setSelectedItemIndex (1, juce::sendNotificationSync);
    check (static_cast<int> (modelValue->load()) == 1,
           "selecting LiveTrack RNNoise updates parameter",
           juce::String (modelValue->load()));
    check (combo->getText() == "LiveTrack RNNoise",
           "selected model name is displayed", combo->getText());

    auto* gatePanel = editor->findChildWithID ("vadGatePanel");
    auto* gate = gatePanel != nullptr
                     ? dynamic_cast<juce::ToggleButton*> (gatePanel->findChildWithID ("vadGate"))
                     : nullptr;
    check (gate != nullptr, "gate toggle belongs to the gate panel");
    if (gate == nullptr)
        return 1;

    check (gatePanel->getLocalBounds().reduced (6).contains (gate->getBounds()),
           "gate toggle sits inside the panel border");
    check (gate->getToggleState(), "gate starts enabled");
    check (gate->getTooltip().isNotEmpty(), "gate explains its effect on lookahead");

    if (argc == 2)
    {
        const juce::File target (juce::String::fromUTF8 (argv[1]));
        if (target.exists() || ! target.hasFileExtension (".png"))
            return 1;
        const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        juce::FileOutputStream output (target);
        check (output.openedOk() && juce::PNGImageFormat().writeImageToStream (snapshot, output),
               "write editor preview");
    }

    auto* threshold = dynamic_cast<juce::Slider*> (findControl (*gatePanel, "vadThreshold"));
    check (threshold != nullptr
               && threshold->getValueFromText ("1 %") == 0.01
               && threshold->getValueFromText ("0.5") == 0.005
               && threshold->getTextFromValue (0.005) == "0.5 %",
           "percentage fields interpret typed values as percentage points");

    auto* gateParameter = processor.getValueTreeState().getParameter ("vadGate");
    auto* lookahead = processor.getValueTreeState().getParameter ("vadRetroactiveGracePeriod");
    lookahead->setValueNotifyingHost (lookahead->convertTo0to1 (40.0f));
    check (processor.getLatencyTenthsMs() == 700 && processor.getLatencySamples() == 3360,
           "40 ms lookahead adds to the displayed delay");
    if (latency != nullptr)
    {
        for (int i = 0; i < 100 && latency->getText() != "Latency 70.0 ms"; ++i)
        {
            juce::Thread::sleep (10);
            juce::Timer::callPendingTimersSynchronously();
        }
        check (latency->getText() == "Latency 70.0 ms", "open editor tracks host changes");
    }
    gate->setToggleState (false, juce::sendNotificationSync);
    check (gateParameter->getValue() == 0.0f, "gate toggle updates the parameter");
    check (processor.getLatencyTenthsMs() == 300 && processor.getLatencySamples() == 1440,
           "gate off removes lookahead from display and host");

    constexpr const char* gateIds[] {
        "vadThreshold", "vadGracePeriod", "gateFloor",
        "gateAttack", "gateRelease", "vadRetroactiveGracePeriod"
    };
    for (const auto* id : gateIds)
    {
        auto* control = findControl (*gatePanel, id);
        check (control != nullptr && ! control->isEnabled(), "gate parameter disabled", id);
    }
    check (combo->isEnabled(), "model selection stays enabled while the gate is off");

    gateParameter->setValueNotifyingHost (1.0f);
    check (gate->getToggleState(), "host parameter updates the gate toggle");
    for (const auto* id : gateIds)
    {
        auto* control = findControl (*gatePanel, id);
        check (control != nullptr && control->isEnabled(), "gate parameter re-enabled", id);
    }

    lookahead->setValueNotifyingHost (0.0f);
    processor.prepareToPlay (44100.0, 256);
    check (processor.getLatencyTenthsMs() == 335 && processor.getLatencySamples() == 1478,
           "resampling delay shown at 44.1 kHz");
    processor.prepareToPlay (96000.0, 64);
    check (processor.getLatencyTenthsMs() == 323 && processor.getLatencySamples() == 3104,
           "resampling delay shown at 96 kHz");
    processor.releaseResources();
    check (processor.getLatencyTenthsMs() < 0, "stale rate cleared after release");
    editor.reset();

    std::printf ("%s (%d failures)\n", failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
