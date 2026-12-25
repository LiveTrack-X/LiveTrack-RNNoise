// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
//
// Regression test for the Model selector: JUCE's ComboBoxAttachment
// synchronises the selected index but does not populate the combo box,
// so the editor must add the AudioParameterChoice items itself. The
// shipped v0.0.1 editor showed "(no choices)" because of this.
// Build with -DLIVETRACK_RNNOISE_BUILD_TESTS=ON; on headless Linux run
// under xvfb-run (the CI workflow does).
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cstdio>
#include <memory>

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
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    LiveTrackRNNoiseProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    check (editor != nullptr, "editor created");
    if (editor == nullptr)
        return 1;

    auto* combo = findComboBox (*editor);
    check (combo != nullptr, "model combo box present");
    if (combo == nullptr)
        return 1;

    check (combo->getNumItems() == 2, "model combo has two choices",
           juce::String (combo->getNumItems()));
    check (combo->getItemText (0) == "Original", "first choice is Original",
           combo->getItemText (0));
    check (combo->getItemText (1) == "LiveTrack RNNoise",
           "second choice is LiveTrack RNNoise", combo->getItemText (1));

    // The retrained model blob ships in this repository, so it must
    // actually load (hasRetrainedModel() probes rnnoise_create, it is
    // not just "blob present") and be the default selection. In
    // v0.0.1/v0.0.2 the blob was rejected by the stock init and the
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

    editor.reset();

    std::printf ("%s (%d failures)\n", failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
