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

#include <algorithm>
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


void checkChannelSelector (LiveTrackRNNoiseProcessor& processor, juce::Component& editor)
{
    auto* mono = dynamic_cast<juce::TextButton*> (findControl (editor, "channelMono"));
    auto* stereo = dynamic_cast<juce::TextButton*> (findControl (editor, "channelStereo"));
    auto& state = processor.getValueTreeState();
    auto* mode = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter ("channelMode"));
    check (mono && stereo && mode, "both channel modes are available");
    if (mono == nullptr || stereo == nullptr || mode == nullptr)
        return;

    check (mode->choices == juce::StringArray { "Stereo", "Mono" }
               && mode->getIndex() == 0 && stereo->getToggleState() && ! mono->getToggleState(),
           "Stereo preserves existing routing on first load");
    check (mode->getParameterIndex() == 11 && mode->getVersionHint() == 2
               && processor.getBypassParameter()->getParameterIndex() == 10,
           "new mode appended after the existing controls");
    auto* panel = findControl (editor, "channelMode");
    check (panel != nullptr && mono->getParentComponent() == panel && stereo->getParentComponent() == panel
               && ! mono->getBounds().intersects (stereo->getBounds())
               && panel->getLocalBounds().contains (mono->getBounds())
               && panel->getLocalBounds().contains (stereo->getBounds()),
           "channel buttons fit in the suppression panel");
    check (mono->getTooltip().isNotEmpty() && stereo->getTooltip().isNotEmpty(),
           "both channel choices explain their routing");

    auto* source = dynamic_cast<juce::ComboBox*> (findControl (editor, "monoSource"));
    auto* start = dynamic_cast<juce::ComboBox*> (findControl (editor, "startup"));
    auto* signal = dynamic_cast<juce::ToggleButton*> (findControl (editor, "startupOnSignal"));
    auto* level = dynamic_cast<juce::ComboBox*> (findControl (editor, "startupLevel"));
    auto* detection = dynamic_cast<juce::ComboBox*> (findControl (editor, "autoLevel"));
    check (source && start && signal && level && detection, "source and startup controls exist");
    if (source == nullptr || start == nullptr || signal == nullptr || level == nullptr || detection == nullptr)
        return;
    check (! source->isEnabled() && source->getNumItems() == 4 && source->getText() == "Average"
               && start->getNumItems() == 3 && start->getText() == "Soft (1 ms)",
           "fresh Stereo disables source and uses a soft start");

    check (! level->isVisible() && level->getNumItems() == 4 && level->getText() == "Any"
               && level->getTooltip().isNotEmpty(), "the optional startup level defaults to Any");
    auto* autoLevel = state.getParameter ("autoLevel");
    check (autoLevel != nullptr && autoLevel->getParameterIndex() == 16 && autoLevel->getVersionHint() == 5
               && ! detection->isVisible() && detection->getNumItems() == 4 && detection->getText() == "-100 dB"
               && detection->getTooltip().isNotEmpty(), "Auto Level is appended with the legacy peak threshold");
    const auto sourceBounds = source->getBounds();
    const auto startBounds = start->getBounds();
    check (signal->isEnabled() && ! signal->getToggleState() && signal->getTooltip().isNotEmpty()
               && signal->getParentComponent() == start->getParentComponent()
               && ! signal->getBounds().intersects (start->getBounds())
               && signal->getParentComponent()->getLocalBounds().contains (signal->getBounds()),
           "On signal is visible, initially off and clear of the startup menu");
    start->setSelectedItemIndex (0, juce::sendNotificationSync);
    check (! signal->isEnabled(), "Startup Off disables the signal trigger");
    start->setSelectedItemIndex (1, juce::sendNotificationSync);
    check (signal->isEnabled(), "Soft enables the signal trigger");

    auto previous = state.copyState();
    for (auto id : { "monoSource", "startup", "startupOnSignal", "startupLevel", "autoLevel" })
        previous.removeChild (previous.getChildWithProperty ("id", id), nullptr);
    auto child = previous.getChildWithProperty ("id", "channelMode");
    check (child.isValid(), "channel mode is included in state");
    previous.removeChild (child, nullptr);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*previous.createXml(), old);
    const auto latency = processor.getLatencySamples();
    mono->setToggleState (true, juce::sendNotificationSync);
    check (mode->getIndex() == 1 && mono->getToggleState() && ! stereo->getToggleState(),
           "Mono selects the host parameter and clears Stereo");
    check (source->isEnabled(), "Mono enables its source selector on a stereo bus");
    check (! detection->isVisible(), "Average has no detector");
    source->setSelectedItemIndex (1, juce::sendNotificationSync);
    check (detection->isVisible() && detection->isEnabled()
               && ! detection->getBounds().intersects (source->getBounds())
               && sourceBounds.contains (detection->getBounds()) && sourceBounds.contains (source->getBounds())
               && detection->getWidth() >= 90 && source->getWidth() >= 90,
           "Auto L/R shows a separate level control in the source field");
    detection->setSelectedItemIndex (2, juce::sendNotificationSync);
    check (state.getRawParameterValue ("autoLevel")->load() == ChannelRouting::minus72
               && detection->getText() == "-72 dB" && level->getText() == "Any",
           "the two peak level controls are independent");
    start->setSelectedItemIndex (2, juce::sendNotificationSync);
    signal->setToggleState (true, juce::sendNotificationSync);
    check (state.getRawParameterValue ("startupOnSignal")->load() == 1.0f,
           "On signal updates the host parameter");
    check (level->isVisible() && level->isEnabled() && start->getText() == "Quiet"
               && ! level->getBounds().intersects (start->getBounds())
               && startBounds.contains (level->getBounds()) && startBounds.contains (start->getBounds())
               && level->getWidth() >= 84 && start->getWidth() >= 70,
           "enabling On signal shows two separate controls without resizing the editor");
    level->setSelectedItemIndex (3, juce::sendNotificationSync);
    check (state.getRawParameterValue ("startupLevel")->load() == StartupEnvelope::minus66
               && level->getText() == "-66 dB", "the level menu updates the host parameter");
    check (state.getRawParameterValue ("monoSource")->load() == 1.0f
               && state.getRawParameterValue ("startup")->load() == 2.0f,
           "source and startup selections reach the host");
    juce::MemoryBlock saved;
    processor.getStateInformation (saved);
    processor.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    check (mode->getIndex() == 0 && ! mono->getToggleState() && stereo->getToggleState()
               && state.getRawParameterValue ("monoSource")->load() == 0.0f
               && state.getRawParameterValue ("startup")->load() == 1.0f
               && ! signal->getToggleState() && ! level->isVisible() && level->getText() == "Any"
               && ! detection->isVisible() && detection->getText() == "-100 dB" && source->getBounds() == sourceBounds
               && start->getText() == "Soft (1 ms)" && start->getBounds() == startBounds,
           "legacy preset restores Stereo, Average and Soft at host start");
    processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    check (mode->getIndex() == 1 && mono->getToggleState() && ! stereo->getToggleState()
               && state.getRawParameterValue ("monoSource")->load() == 1.0f
               && state.getRawParameterValue ("startup")->load() == 2.0f
               && signal->getToggleState() && level->isVisible() && level->getSelectedItemIndex() == 3
               && detection->isVisible() && detection->getSelectedItemIndex() == 2,
           "new preset restores Mono, Auto L/R, Quiet, On signal and its level");
    auto prior = state.copyState();
    prior.removeChild (prior.getChildWithProperty ("id", "autoLevel"), nullptr);
    juce::AudioProcessor::copyXmlToBinary (*prior.createXml(), old);
    processor.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    check (detection->isVisible() && detection->getText() == "-100 dB" && level->getText() == "-66 dB",
           "a stored startup level cannot change Auto L/R sensitivity in an older project");
    prior.removeChild (prior.getChildWithProperty ("id", "startupLevel"), nullptr);
    juce::AudioProcessor::copyXmlToBinary (*prior.createXml(), old);
    processor.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    check (signal->getToggleState() && level->getText() == "Any" && level->isVisible(),
           "existing On signal presets retain their first nonzero trigger");
    auto routed = state.copyState();
    routed.removeChild (routed.getChildWithProperty ("id", "startupOnSignal"), nullptr);
    juce::AudioProcessor::copyXmlToBinary (*routed.createXml(), old);
    processor.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    check (! signal->getToggleState() && mode->getIndex() == 1 && start->getSelectedItemIndex() == 2,
           "a previous Quiet preset retains its host start time");
    stereo->setToggleState (true, juce::sendNotificationSync);
    check (mode->getIndex() == 0 && ! mono->getToggleState(),
           "Stereo updates the host parameter");
    mode->setValueNotifyingHost (1.0f);
    check (mono->getToggleState() && ! stereo->getToggleState(), "host selects Mono");
    mode->setValueNotifyingHost (0.0f);
    check (! mono->getToggleState() && stereo->getToggleState()
               && processor.getLatencySamples() == latency, "host restores Stereo without extra latency");
    processor.setStateInformation (old.getData(), static_cast<int> (old.getSize()));
    source->setSelectedItemIndex (0, juce::sendNotificationSync);
    start->setSelectedItemIndex (1, juce::sendNotificationSync);
}

void checkChannelAudio()
{
    constexpr int samples = 17513;
    juce::AudioBuffer<float> source (2, samples);
    for (int i = 0; i < samples; ++i)
    {
        source.setSample (0, i, 0.3f * std::sin (0.04f * i) + 0.06f * std::cos (0.29f * i));
        source.setSample (1, i, 0.2f * std::cos (0.07f * i));
    }

    LiveTrackRNNoiseProcessor stereo, mono;
    auto layout = mono.getBusesLayout();
    layout.getChannelSet (true, 0) = juce::AudioChannelSet::mono();
    layout.getChannelSet (false, 0) = juce::AudioChannelSet::mono();
    check (mono.setBusesLayout (layout), "host mono layout accepted");
    if (mono.getTotalNumInputChannels() != 1)
        return;

    auto set = [] (LiveTrackRNNoiseProcessor& p, const char* name, float normalised) {
        p.getValueTreeState().getParameter (name)->setValueNotifyingHost (normalised);
    };
    juce::MidiBuffer events;
    auto run = [&] (LiveTrackRNNoiseProcessor& p, juce::AudioBuffer<float>& x) {
        int offset = 0;
        for (const int length : { 1, 127, 353, 1, 503, 8193, 8335 })
        {
            juce::AudioBuffer<float> part (x.getArrayOfWritePointers(), x.getNumChannels(), offset, length);
            p.processBlock (part, events);
            offset += length;
        }
        check (offset == samples, "all irregular and oversized blocks covered");
    };

    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        for (float mix : { 0.0f, 0.97f, 1.0f })
        {
            juce::AudioBuffer<float> pair, single (1, samples);
            pair.makeCopyOf (source);
            for (int i = 0; i < samples; ++i)
                single.setSample (0, i, 0.5f * source.getSample (0, i) + 0.5f * source.getSample (1, i));
            for (auto* p : { &stereo, &mono })
            {
                set (*p, "vadGate", mix == 1.0f ? 1.0f : 0.0f);
                set (*p, "mix", mix);
                set (*p, "channelMode", 0.0f);
                p->prepareToPlay (rate, 128);
            }
            // The host may restore Mono after prepare and before the first block.
            set (stereo, "channelMode", 1.0f);
            run (stereo, pair);
            run (mono, single);
            bool match = true;
            for (int i = 0; i < samples; ++i)
                match = match && pair.getSample (0, i) == single.getSample (0, i)
                              && pair.getSample (1, i) == single.getSample (0, i);
            check (match && single.getMagnitude (0, samples) > 0.000001f
                       && mono.hasMonoInput() && ! stereo.hasMonoInput(),
                   "Mono matches the same average on a single input", juce::String (rate, 0));
        }
    }

    set (stereo, "mix", 0.0f);
    set (stereo, "vadGate", 0.0f);
    set (stereo, "channelMode", 0.0f);
    stereo.prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> pair;
    pair.makeCopyOf (source);
    run (stereo, pair);
    const int latency = stereo.getLatencySamples();
    bool separated = latency == 1440;
    for (int i = latency; i < samples; ++i)
        for (int ch = 0; ch < 2; ++ch)
            separated = separated && pair.getSample (ch, i) == source.getSample (ch, i - latency);
    check (separated, "Stereo passes both channels separately at zero Mix");

    // A live change must fold the already queued audio as well as the next input.
    set (stereo, "channelMode", 1.0f);
    pair.makeCopyOf (source);
    run (stereo, pair);
    bool folded = true;
    for (int i = 480; i < samples; ++i)
        folded = folded && pair.getSample (0, i) == pair.getSample (1, i);
    check (folded, "live Mono transition completes in 10 ms");
    set (stereo, "bypass", 1.0f);
    pair.makeCopyOf (source);
    run (stereo, pair);
    bool dry = true;
    for (int i = 0; i < samples; ++i)
        for (int ch = 0; ch < 2; ++ch)
            dry = dry && pair.getSample (ch, i) == source.getSample (ch, i);
    check (dry, "Bypass retains the original stereo input in Mono mode");

    set (stereo, "bypass", 0.0f);
    set (stereo, "channelMode", 0.0f);
    pair.makeCopyOf (source);
    run (stereo, pair);
    bool restored = true;
    for (int i = latency + 480; i < samples; ++i)
        for (int ch = 0; ch < 2; ++ch)
            restored = restored && pair.getSample (ch, i) == source.getSample (ch, i - latency);
    check (restored && stereo.getLatencySamples() == latency, "stereo image restored after the queued audio");
}
void checkAutomaticSource()
{
    auto run = [] (ChannelRouting& router, float l, float r, int count) {
        bool good = true;
        float value = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            float a = l, b = r;
            router.foldInput (&a, &b, 1);
            good = good && a == b && std::abs (a) <= std::max (std::abs (l), std::abs (r)) + 1.0e-6f;
            value = a;
        }
        check (good, "auto fold is equal on both channels and stays within input peaks");
        return value;
    };

    ChannelRouting router;
    router.prepare (48000.0);
    router.setMode (true, true, ChannelRouting::automatic);
    check (run (router, 0.0f, 0.0f, 33) == 0.0f, "an initial pause stays silent");
    check (run (router, 1.0e-9f, 0.0f, 1) == 1.0e-9f
               && run (router, 0.0f, -1.0e-5f, 1) == -1.0e-5f,
           "sub-threshold starts on a single connected side retain unity gain");
    check (run (router, 1.0e-6f, -1.0e-6f, 1) == 0.0f,
           "a tiny sample does not latch a side or replace the default balance");
    check (run (router, 0.4f, 0.0f, 1) == 0.4f, "left only starts at full level");
    check (run (router, 0.4f, 0.2f, 480) == 0.3f, "both inputs return to average");
    check (run (router, 0.4f, 0.0f, 11999) == 0.2f, "short gaps do not trigger a gain change");
    check (run (router, 0.4f, 0.0f, 480) == 0.4f, "silent side detection uses 250 ms plus transition");
    check (run (router, 0.0f, 0.0f, 13000) == 0.0f
               && run (router, 0.0f, -2.0e-7f, 4) == -2.0e-7f
               && run (router, 0.0f, -0.2f, 1) == -0.2f,
           "a new phrase can start on the other channel");
    check (run (router, 0.000001f, -0.2f, 480) == -0.2f, "inaudible offset does not select the quiet input");
    check (run (router, 0.000001f, 0.0f, 8) == 0.0f,
           "the active channel holds through zero crossings on the selected side");
    router.setMode (true, false, ChannelRouting::leftOnly);
    check (run (router, 0.4f, 0.2f, 480) == 0.4f, "manual left ignores the other input");
    router.setMode (true, false, ChannelRouting::rightOnly);
    check (run (router, 0.4f, 0.2f, 480) == 0.2f, "manual right ignores the other input");
    router.setMode (true, false, ChannelRouting::average);
    check (run (router, 0.4f, -0.4f, 480) == 0.0f, "opposite equal inputs cancel in Average");
}

void checkAutoLevel()
{
    for (int rate : { 8000, 44100, 48000, 96000, 192000 })
        for (int level = 0; level < 4; ++level)
        {
            const float minimum = ChannelRouting::detectionPeak (level);
            const float above = std::nextafter (minimum, 1.0f);
            ChannelRouting normal, swapped;
            for (auto* route : { &normal, &swapped })
            {
                route->prepare (rate);
                route->setMode (true, true, ChannelRouting::automatic, level);
            }
            bool symmetric = true;
            auto next = [&] (float left, float right) {
                float a = left, b = right, c = right, d = left;
                normal.foldInput (&a, &b, 1);
                swapped.foldInput (&c, &d, 1);
                symmetric = symmetric && a == b && b == c && c == d
                            && std::abs (a) <= juce::jmax (std::abs (left), std::abs (right)) + 1.0e-7f;
                return a;
            };
            using Side = ChannelRouting::Activity;
            check (next (minimum, 0.0f) == minimum && normal.autoActivity() == Side::inactive,
                   "quiet samples on a single connected channel retain unity without arming activity");
            check (next (above, -minimum) == above && normal.autoActivity() == Side::left
                       && swapped.autoActivity() == Side::right, "only peaks above the detector threshold count");
            for (int i = 0; i < rate / 50; ++i)
                next (0.2f, -above);
            check (normal.autoActivity() == Side::both && next (0.5f, -0.25f) == 0.125f,
                   "dual active channels return to average");
            for (int i = 0; i < rate / 4 - 1; ++i)
                next (0.25f, -minimum);
            check (normal.autoActivity() == Side::both, "activity lasts through short gaps");
            next (0.25f, minimum);
            check (normal.autoActivity() == Side::left, "inactive channel expires at 250 ms");
            for (int i = 0; i < rate / 50; ++i)
                next (0.25f, minimum);
            check (next (0.25f, minimum) == 0.25f, "a quiet spare input no longer halves the microphone level");
            for (int i = 0; i < rate / 2; ++i)
                next (i < rate / 8 ? -0.07f : minimum, 0.17f);
            check (next (minimum, -0.1f) == -0.1f && symmetric,
                   "left and right swaps are sample-exact across every gain ramp");
        }

    ChannelRouting gain;
    gain.prepare (48000.0);
    gain.setMode (true, true, ChannelRouting::automatic);
    auto one = [&] {
        float left = 0.5f, right = 0.00003f;
        gain.foldInput (&left, &right, 1);
        return left;
    };
    const auto average = one();
    gain.setMode (true, false, ChannelRouting::automatic, ChannelRouting::minus84);
    check (average > 0.25f && average < 0.26f && one() == average,
           "raising the level does not abruptly drop the other channel");
    for (int i = 0; i < 12480; ++i)
        one();
    check (one() == 0.5f, "new sensitivity is effective while running");
    gain.setMode (true, false, ChannelRouting::automatic);
    const auto fading = one();
    check (fading < 0.5f && fading > 0.49f, "lowering the threshold fades the second channel in");
    for (int i = 0; i < 480; ++i)
        one();
    check (one() == average, "restoring the original threshold restores both inputs");
}

void checkLateStart()
{
    using Phase = StartupEnvelope::Phase;
    bool matched = true;
    for (int mode : { StartupEnvelope::off, StartupEnvelope::soft, StartupEnvelope::quiet })
        for (bool wait : { false, true })
            for (int prefix : { 1, 1439, 1440, 1465, 1488, 6241, 6983, 10037 })
            {
                // Restore the preset before any real input. The absolute
                // timeline still belongs to the host when On signal is off.
                StartupEnvelope a, b;
                a.start (mode, 1440, 48000.0, wait);
                b.start (StartupEnvelope::quiet, 1440, 48000.0, ! wait);
                juce::AudioBuffer<float> zeros (1, prefix);
                zeros.clear();
                for (auto* e : { &a, &b })
                {
                    const int skip = e->leadingSilence (zeros.getArrayOfReadPointers(), 1, prefix, 1440);
                    e->apply (nullptr, 0, prefix, false, skip);
                    matched = matched && e->beforeSignal();
                }
                b.restore (mode, 1440, 48000.0, wait);
                matched = matched && a.phase() == b.phase();
                constexpr int size = 8111;
                juce::AudioBuffer<float> values (2, size);
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto& e = ch == 0 ? a : b;
                    auto* data = values.getWritePointer (ch);
                    std::fill_n (data, size, 1.0f);
                    data[0] = 1.e-13f;
                    const float* first[] { data };
                    const int skip = e.leadingSilence (first, 1, size, 1440);
                    matched = matched && ! e.beforeSignal() && skip == 0;
                    e.apply (&data, 1, size, true, skip);
                    matched = matched && e.phase() == Phase::complete;
                    e.restore (StartupEnvelope::quiet, 6240, 48000.0, true);
                    matched = matched && e.phase() == Phase::complete && ! e.beforeSignal();
                }
                matched = matched && std::equal (values.getReadPointer (0), values.getReadPointer (0) + size,
                                                  values.getReadPointer (1));
            }
    check (matched, "late settings preserve host time or wait for input exactly once");

    ChannelRouting route;
    juce::AudioBuffer<float> bus (2, 32);
    bus.clear();
    route.prepare (48000.0);
    route.setBlockMode (false, ChannelRouting::average, bus);
    route.setBlockMode (true, ChannelRouting::leftOnly, bus);
    bus.setSample (1, 0, 0.25f);
    route.setBlockMode (true, ChannelRouting::leftOnly, bus);
    auto fold = [&] { route.foldInput (bus.getWritePointer (0), bus.getWritePointer (1), bus.getNumSamples()); };
    fold();
    check (bus.getMagnitude (0, 32) == 0.0f, "discarded input does not reach the selected signal");
    std::fill_n (bus.getWritePointer (1), 32, 0.25f);
    route.setBlockMode (true, ChannelRouting::rightOnly, bus);
    fold();
    check (bus.getSample (0, 0) > 0.0f && bus.getSample (0, 31) < 0.02f,
           "source switches still ramp after activity on a discarded input");
}

void checkStartupLatency()
{
    // A late restore grows the delay by 100 ms, drops it again partway
    // through a frame, then restores a smaller amount during the drain.
    for (bool wait : { false, true })
    {
        StartupEnvelope e;
        e.start (StartupEnvelope::quiet, 1440, 48000.0, wait);
        auto advance = [&] (int count) { e.apply (nullptr, 0, count, false); };
        if (wait)
        {
            e.updateLatency (6240, 480);
            const float signal[] { 0.0f, 0.002f };
            const float* input[] { signal };
            check (e.leadingSilence (input, 1, 2, 1440) == 1, "latency is captured on first signal");
        }
        advance (111);
        e.updateLatency (6240, 369);
        advance (6370 - 111);
        using Phase = StartupEnvelope::Phase;
        check (e.phase() == Phase::muted, "longer lookahead extends the initial mute");
        e.updateLatency (1440, 350);
        advance (349);
        check (e.phase() == Phase::muted, "old audio is held until the rendered frame drains");
        e.updateLatency (2400, 1);
        advance (480);
        check (e.phase() == Phase::muted, "last sample before the revised deadline");
        advance (1);
        check (e.phase() == Phase::fading, "a second restore does not stack the previous buffered tail");
        advance (1);
        e.updateLatency (6240, 480);
        advance (959);
        check (e.phase() == Phase::complete, "lookahead cannot restart a fade in progress");
        e.updateLatency (1440, 480);
        check (e.phase() == Phase::complete, "startup stays complete after a later change");
    }
}

void checkStartup()
{
    LiveTrackRNNoiseProcessor p;
    juce::MidiBuffer events;
    juce::AudioBuffer<float> buffer (2, 12000);
    auto fill = [&] {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                buffer.setSample (ch, i, 0.31f);
    };
    auto loudest = [&] (int length) { return buffer.getMagnitude (0, length); };

    fill();
    p.processBlock (buffer, events);
    check (loudest (12000) == 0.0f, "no dry leak before preparation");
    p.prepareToPlay (0.0, 128);
    fill();
    p.processBlock (buffer, events);
    check (loudest (12000) == 0.0f, "no dry leak at unsupported rates");
    p.getBypassParameter()->setValueNotifyingHost (1.0f);
    fill();
    p.processBlock (buffer, events);
    check (loudest (12000) == 0.31f, "explicit Bypass remains dry even when unprepared");
    p.getBypassParameter()->setValueNotifyingHost (0.0f);

    for (int mode : { StartupEnvelope::off, StartupEnvelope::soft, StartupEnvelope::quiet })
    {
        StartupEnvelope envelope;
        envelope.start (mode, 1440, 48000.0);
        const int silence = mode == StartupEnvelope::off ? 0 : (mode == StartupEnvelope::soft ? 1440 : 6240);
        const int rise = mode == StartupEnvelope::off ? 0 : (mode == StartupEnvelope::soft ? 48 : 960);
        fill();
        for (int offset = 0; offset < 12000; offset += 137)
        {
            float* out[] { buffer.getWritePointer (0, offset), buffer.getWritePointer (1, offset) };
            envelope.apply (out, 2, std::min (137, 12000 - offset), true);
        }

        bool valid = true;
        for (int i = 0; i < 12000; ++i)
        {
            const float v = buffer.getSample (0, i);
            valid = valid && buffer.getSample (1, i) == v
                          && (i >= silence || v == 0.0f)
                          && (i < silence + rise || v == 0.31f)
                          && (i == 0 || v >= buffer.getSample (0, i - 1));
        }
        check (valid, "startup follows the original sample clock without overshoot", juce::String (mode));
    }

    auto& state = p.getValueTreeState();
    p.prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> mismatch (3, 128);
    for (int ch = 0; ch < 3; ++ch)
        juce::FloatVectorOperations::fill (mismatch.getWritePointer (ch), 0.31f, 128);
    p.processBlock (mismatch, events);
    check (mismatch.getMagnitude (0, 128) == 0.0f, "mismatched channel count cannot leak dry audio");

    state.getParameter ("startup")->setValueNotifyingHost (1.0f);
    state.getParameter ("vadRetroactiveGracePeriod")->setValueNotifyingHost (0.4f);
    state.getParameter ("mix")->setValueNotifyingHost (0.5f);
    p.prepareToPlay (48000, 128);
    fill();
    p.processBlock (buffer, events);
    check (p.getLatencySamples() == 3360 && loudest (8160) == 0.0f
               && buffer.getMagnitude (9120, 2880) > 0.001f,
           "Quiet also covers the saved dry blend and active lookahead");
    state.getParameter ("startup")->setValueNotifyingHost (0.5f);
    fill();
    p.processBlock (buffer, events);
    check (loudest (1440) > 0.001f, "changing Startup midstream does not re-mute the input");

    // Simulate VST3 setProcessing(false) without another prepareToPlay.
    p.reset();
    buffer.clear();
    p.processBlock (buffer, events);
    check (loudest (12000) == 0.0f, "reset discards queued audio, dry blend and recurrent history");
    state.getParameter ("startup")->setValueNotifyingHost (1.0f);
    p.reset();
    fill();
    p.processBlock (buffer, events);
    check (loudest (8160) == 0.0f && buffer.getMagnitude (9120, 2880) > 0.001f,
           "host reset re-arms Quiet with the updated settings");
    state.getParameter ("startup")->setValueNotifyingHost (0.5f);

    // An empty block must not consume the envelope or lock in the old preset.
    p.prepareToPlay (48000, 128);
    juce::AudioBuffer<float> empty (2, 0);
    p.processBlock (empty, events);
    state.getParameter ("startup")->setValueNotifyingHost (1.0f);
    fill();
    p.processBlock (buffer, events);
    check (loudest (8160) == 0.0f && buffer.getMagnitude (9120, 2880) > 0.001f,
           "the first real block uses the last startup choice");

    state.getParameter ("vadGate")->setValueNotifyingHost (0.0f);
    p.prepareToPlay (48000, 128);
    fill();
    p.processBlock (buffer, events);
    check (p.getLatencySamples() == 1440 && loudest (6240) == 0.0f
               && buffer.getMagnitude (7200, 960) > 0.001f,
           "inactive lookahead does not delay the Quiet opening");

    state.getParameter ("mix")->setValueNotifyingHost (0.0f);
    p.prepareToPlay (48000, 128);
    fill();
    p.processBlock (buffer, events);
    check (loudest (1440) == 0.0f && buffer.getSample (0, 1440) == 0.31f,
           "Mix zero is the aligned dry timing reference in Quiet");

    state.getParameter ("mix")->setValueNotifyingHost (1.0f);
    p.getBypassParameter()->setValueNotifyingHost (1.0f);
    p.prepareToPlay (48000, 128);
    fill();
    p.processBlock (buffer, events);
    check (buffer.getSample (0, 0) == 0.31f && buffer.getSample (1, 11999) == 0.31f,
           "explicit Bypass overrides Quiet");
    p.getBypassParameter()->setValueNotifyingHost (0.0f);
    p.releaseResources();
    fill();
    p.processBlock (buffer, events);
    check (loudest (12000) == 0.0f, "no dry leak after release");
}

void checkStartupLevel()
{
    using E = StartupEnvelope;
    const float expected[] { 0.0f, 0.00006309573f, 0.00025118864f, 0.00050118723f };
    bool ok = true;
    for (int index : { E::any, E::minus84, E::minus72, E::minus66 })
    {
        const float peak = E::triggerPeak (index);
        ok = ok && std::abs (peak - expected[index]) < 1.0e-9f;
        for (int side : { 0, 1 })
            for (float sign : { 1.0f, -1.0f })
                for (int pos : { 0, 1, 62, 479, 480, 1023 })
                {
                    E e;
                    e.start (E::soft, 1440, 48000.0, true, index);
                    juce::AudioBuffer<float> in (2, 1024);
                    for (int ch = 0; ch < 2; ++ch)
                        juce::FloatVectorOperations::fill (in.getWritePointer (ch), sign * peak, 1024);
                    auto* source = in.getArrayOfReadPointers();
                    // Equality must leave the timer waiting, on both polarities.
                    ok = ok && e.leadingSilence (source, 2, 1024, 1440) == 1024 && e.beforeSignal();
                    const float above = peak == 0.0f ? 1.0e-12f : std::nextafter (peak, 1.0f);
                    in.setSample (side, pos, sign * above);
                    ok = ok && e.leadingSilence (source, 2, 1024, 1440) == pos && ! e.beforeSignal();
                    // A pause, including a long one, never arms it again.
                    in.clear();
                    ok = ok && e.leadingSilence (source, 2, 1024, 1440) == 0 && ! e.waitingForSignal();
                }
    }
    check (ok, "startup trigger uses a strict sample peak on either selected channel");

    LiveTrackRNNoiseProcessor p;
    auto& state = p.getValueTreeState();
    const auto set = [&] (const char* id, float value) {
        auto* param = state.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    set ("channelMode", 1.0f);
    set ("monoSource", ChannelRouting::rightOnly);
    set ("startup", E::quiet);
    set ("startupOnSignal", 1.0f);
    set ("startupLevel", E::minus72);
    set ("mix", 0.97f);
    p.prepareToPlay (48000.0, 127);
    juce::MidiBuffer midi;
    const auto process = [&] (float right, int n) {
        juce::AudioBuffer<float> b (2, n);
        juce::FloatVectorOperations::fill (b.getWritePointer (0), 0.23f, n);
        juce::FloatVectorOperations::fill (b.getWritePointer (1), right, n);
        p.processBlock (b, midi);
        return b.getMagnitude (0, n);
    };
    check (process (0.0001f, 22001) == 0.0f && p.getInputStatus().phase == E::Phase::waiting,
           "discarded loud input and selected faint noise cannot start the timer");
    set ("startupLevel", E::minus84);
    check (process (-0.0001f, 6240) == 0.0f && p.getInputStatus().phase == E::Phase::fading,
           "lowering the threshold while waiting uses the next qualifying sample");
    set ("startupLevel", E::minus66);
    process (-0.0001f, 960);
    check (process (-0.0001f, 8000) > 0.0f && p.getInputStatus().signalLevel == E::minus84,
           "later changes cannot close the stream, including at very low levels");
    p.reset();
    check (process (0.0001f, 17000) == 0.0f && p.getInputStatus().signalLevel == E::minus66,
           "reset picks up the stored level");
    set ("bypass", 1.0f);
    check (process (0.0001f, 17) == 0.23f, "explicit Bypass retains the original channels");
    set ("bypass", 0.0f);
    set ("vadGate", 0.0f);
    set ("mix", 0.0f);
    p.reset();
    check (process (0.0001f, 7200) == 0.0001f, "Mix zero retains the routed dry signal while waiting");
    set ("mix", 0.97f);
    set ("startupOnSignal", 0.0f);
    p.reset();
    check (process (0.0001f, 12800) > 0.0f && p.getInputStatus().signalLevel < 0,
           "the stored peak is ignored when On signal is disabled");
    p.releaseResources();
}

void checkManualStartup()
{
    using E = StartupEnvelope;
    bool preserved = true, timed = true, cancel = true;
    juce::MidiBuffer midi;
    for (const int rate : { 44100, 48000, 96000 })
        for (const int mode : { E::soft, E::quiet })
            for (bool wait : { false, true })
            {
                LiveTrackRNNoiseProcessor p, reference;
                const auto set = [] (LiveTrackRNNoiseProcessor& target, const char* id, float value)
                {
                    auto* param = target.getValueTreeState().getParameter (id);
                    param->setValueNotifyingHost (param->convertTo0to1 (value));
                };
                const auto both = [&] (const char* id, float value)
                {
                    for (auto* target : { &p, &reference })
                        set (*target, id, value);
                };
                both ("startup", E::off);
                both ("mix", 0.97f);
                both ("channelMode", wait ? 1.0f : 0.0f);
                both ("monoSource", ChannelRouting::rightOnly);
                both ("vadRetroactiveGracePeriod", wait ? 20.0f : 0.0f);
                for (auto* processor : { &p, &reference })
                    processor->prepareToPlay (rate, 127);

                int cursor = 0;
                auto send = [&] (int length, int lead = 0)
                {
                    juce::AudioBuffer<float> a (2, length);
                    for (int i = 0; i < length; ++i, ++cursor)
                    {
                        a.setSample (0, i, 0.19f * std::cos (cursor * 0.043f));
                        a.setSample (1, i, i < lead ? 1.0e-6f : 0.21f + 0.18f * std::sin (cursor * 0.026f));
                    }
                    juce::AudioBuffer<float> b;
                    b.makeCopyOf (a);
                    p.processBlock (a, midi);
                    reference.processBlock (b, midi);
                    return std::make_pair (std::move (a), std::move (b));
                };
                send (rate / 4 + 137);
                set (p, "startup", static_cast<float> (mode));
                set (p, "startupLevel", E::minus84);
                set (p, "startupOnSignal", wait ? 1.0f : 0.0f);
                const int latency = p.getLatencySamples();
                p.requestStartup();
                p.requestStartup();
                juce::AudioBuffer<float> empty (2, 0);
                p.processBlock (empty, midi);
                timed = timed && p.isStartupQueued();
                const int lead = wait ? 4127 : 0;
                const int mute = lead + latency + (mode == E::quiet ? juce::roundToInt (rate * 0.1) : 0);
                const int fade = juce::roundToInt (rate * (mode == E::quiet ? 0.020 : 0.001));
                const auto audio = send (mute + fade + 4509, lead);
                timed = timed && ! p.isStartupQueued() && p.getLatencySamples() == latency
                              && p.getInputStatus().phase == E::Phase::complete;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto* out = audio.first.getReadPointer (ch);
                    const auto* continuous = audio.second.getReadPointer (ch);
                    timed = timed && audio.second.getMagnitude (ch, 0, mute) > 0.0f
                                  && audio.first.getMagnitude (ch, 0, mute) == 0.0f;
                    for (int j = 0; j < fade; ++j)
                    {
                        const auto x = static_cast<float> (j) / static_cast<float> (fade);
                        const auto gain = x * x * (3.0f - 2.0f * x);
                        timed = timed && out[mute + j] == continuous[mute + j] * gain;
                    }
                    preserved = preserved && audio.second.getMagnitude (ch, mute + fade, 4509) > 0.0f
                               && std::equal (out + mute + fade, out + audio.first.getNumSamples(), continuous + mute + fade);
                }

                // If a dry path takes over between a click and the callback,
                // the action must not mute the stream when wet audio returns.
                p.requestStartup();
                both ("bypass", 1.0f);
                send (187);
                p.requestStartup();
                cancel = cancel && ! p.isStartupQueued();
                both ("bypass", 0.0f);
                p.requestStartup();
                both ("mix", 0.0f);
                send (211);
                p.requestStartup();
                cancel = cancel && ! p.isStartupQueued();
                both ("mix", 0.97f);
                const auto again = send (4096);
                for (int ch = 0; ch < 2; ++ch)
                    cancel = cancel && std::equal (again.first.getReadPointer (ch), again.first.getReadPointer (ch) + 4096,
                                                   again.second.getReadPointer (ch));
                p.requestStartup();
                p.reset();
                cancel = cancel && ! p.isStartupQueued();
            }
    check (timed, "Re-arm starts at the next audio block and observes the selected channel and lookahead");
    check (preserved, "Re-arm preserves the running model and returns to identical output after the fade");
    check (cancel, "Bypass, zero Mix and host resets do not leave a delayed manual mute");
}

void checkFirstSignal()
{
    // Compare a complete envelope with different positions of the first
    // non-zero sample. Include an opening on the right channel only.
    bool timing = true;
    for (int mode : { StartupEnvelope::off, StartupEnvelope::soft, StartupEnvelope::quiet })
        for (int before : { 0, 1, 126, 127, 128, 20561 })
        {
            constexpr int block = 127;
            constexpr int tail = 10300;
            juce::AudioBuffer<float> input (2, before + tail), out (2, before + tail), ref (2, tail);
            input.clear();
            input.setSample (1, before, -1.0e-10f);
            for (int ch = 0; ch < 2; ++ch)
            {
                juce::FloatVectorOperations::fill (out.getWritePointer (ch), 0.3f, out.getNumSamples());
                juce::FloatVectorOperations::fill (ref.getWritePointer (ch), 0.3f, ref.getNumSamples());
            }

            StartupEnvelope trigger, direct;
            trigger.start (mode, 1440, 48000.0, true);
            // Host lookahead can change before the first real input.
            direct.start (mode, 3360, 48000.0);
            direct.apply (ref.getArrayOfWritePointers(), 2, tail, true);
            int skipped = 0;
            for (int i = 0; i < out.getNumSamples(); i += block)
            {
                const int n = std::min (block, out.getNumSamples() - i);
                const float* in[] { input.getReadPointer (0, i), input.getReadPointer (1, i) };
                float* target[] { out.getWritePointer (0, i), out.getWritePointer (1, i) };
                const int prefix = trigger.leadingSilence (in, 2, n, 3360);
                skipped += prefix;
                trigger.apply (target, 2, n, true, prefix);
            }
            timing = timing && ! trigger.waitingForSignal()
                     && skipped == (mode == StartupEnvelope::off ? 0 : before);
            for (int ch = 0; ch < 2; ++ch)
            {
                if (before > 0 && mode != StartupEnvelope::off)
                    timing = timing && out.getMagnitude (ch, 0, before) == 0.0f;
                timing = timing && std::equal (ref.getReadPointer (ch), ref.getReadPointer (ch) + tail,
                                                out.getReadPointer (ch, before));
            }
        }
    check (timing, "digital pre-roll waits once, on either channel, with sample accuracy");

    LiveTrackRNNoiseProcessor p;
    auto& state = p.getValueTreeState();
    state.getParameter ("startup")->setValueNotifyingHost (1.0f);
    state.getParameter ("startupOnSignal")->setValueNotifyingHost (1.0f);
    state.getParameter ("mix")->setValueNotifyingHost (0.5f);
    state.getParameter ("vadGate")->setValueNotifyingHost (0.0f);
    p.prepareToPlay (48000, 128);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> b (2, 12121);
    const auto silent = [&] { b.clear(); p.processBlock (b, midi); };
    const auto right = [&] {
        b.clear();
        juce::FloatVectorOperations::fill (b.getWritePointer (1, 301), 0.3f, 11820);
        p.processBlock (b, midi);
    };

    silent();
    right();
    check (b.getMagnitude (0, 301 + 6240) == 0.0f && b.getMagnitude (1, 7501, 1000) > 0.01f,
           "Quiet covers the first live signal after multiple empty chunks");
    silent();
    silent();
    right();
    check (b.getMagnitude (1, 2000, 1000) > 0.01f, "a pause does not re-arm the startup mute");
    p.reset();
    silent();
    right();
    check (b.getMagnitude (0, 301 + 6240) == 0.0f && b.getMagnitude (1, 7501, 1000) > 0.01f,
           "host reset re-arms the first signal trigger");

    // Only the input selected by the user may consume the wait.
    state.getParameter ("channelMode")->setValueNotifyingHost (1.0f);
    state.getParameter ("monoSource")->setValueNotifyingHost (2.0f / 3.0f);
    p.reset();
    right();
    b.clear();
    juce::FloatVectorOperations::fill (b.getWritePointer (0), 0.3f, b.getNumSamples());
    p.processBlock (b, midi);
    check (b.getMagnitude (0, 6240) == 0.0f && b.getMagnitude (7200, 1000) > 0.01f,
           "a muted input cannot start the envelope before the selected side");
    p.getBypassParameter()->setValueNotifyingHost (1.0f);
    p.reset();
    silent();
    right();
    check (b.getSample (1, 301) == 0.3f && b.getSample (0, 301) == 0.0f,
           "explicit Bypass still returns both original channels while waiting");
}

void writePreview (juce::Component& editor, const juce::File& target)
{
    if (target.exists() || ! target.hasFileExtension (".png"))
    {
        check (false, "preview requires a new PNG path");
        return;
    }
    const auto snapshot = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
    juce::FileOutputStream output (target);
    check (output.openedOk() && juce::PNGImageFormat().writeImageToStream (snapshot, output),
           "write editor preview");
}

void checkSkins (LiveTrackRNNoiseProcessor& p, juce::Component& editor, const juce::File& previews)
{
    using Skin = LiveTrackRNNoiseProcessor::Skin;
    auto* picker = dynamic_cast<juce::ComboBox*> (findControl (editor, "editorSkin"));
    auto* mix = dynamic_cast<juce::Slider*> (findControl (editor, "mix"));
    auto* gate = dynamic_cast<juce::ToggleButton*> (findControl (editor, "vadGate"));
    check (picker && picker->getNumItems() == 3 && picker->getTooltip().isNotEmpty()
               && picker->isVisible() && editor.getLocalBounds().contains (picker->getBounds()),
           "three named skins are accessible in the footer");
    if (! picker || ! mix || ! gate)
        return;

    auto& state = p.getValueTreeState();
    const auto params = state.copyState();
    const auto size = editor.getLocalBounds();
    const auto delay = p.getLatencySamples();
    const auto global = juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::Slider::trackColourId);
    check (state.getParameter ("editorSkin") == nullptr && p.getEditorSkin() == Skin::directPipe,
           "DirectPipe is the default without an automation parameter");
    juce::MemoryBlock initial, saved, finalState;
    p.getStateInformation (initial);
    struct Listener final : juce::AudioProcessorListener
    {
        int changes = 0, parameters = 0;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { ++parameters; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override
        {
            if (d.nonParameterStateChanged)
                ++changes;
        }
    } listener;
    p.addListener (&listener);
    const auto verify = [&] (Skin id, const char* label, juce::uint32 bg, juce::uint32 bar, juce::uint32 tick) {
        const auto snapshot = editor.createComponentSnapshot (size);
        check (p.getEditorSkin() == id && picker->getText() == label
                   && snapshot.getPixelAt (2, 2).getARGB() == bg
                   && mix->findColour (juce::Slider::trackColourId).getARGB() == bar
                   && gate->findColour (juce::ToggleButton::tickColourId).getARGB() == tick,
               "skin updates the canvas, slider and tick in the open editor", label);
        check (p.getLatencySamples() == delay && editor.getLocalBounds() == size
                   && state.copyState().isEquivalentTo (params)
                   && juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::Slider::trackColourId) == global,
               "skin preserves size, host theme, latency and every audio parameter", label);
    };
    verify (Skin::directPipe, "DirectPipe", 0xff1e1e2e, 0xff6c63ff, 0xff63cf74);
    if (previews.isDirectory())
        writePreview (editor, previews.getChildFile ("v1-editor.png"));
    picker->setSelectedId (static_cast<int> (Skin::dpwim), juce::sendNotificationSync);
    verify (Skin::dpwim, "DPWIM", 0xff11171b, 0xff41c7f2, 0xff41c7f2);
    if (previews.isDirectory())
        writePreview (editor, previews.getChildFile ("v1-dpwim.png"));
    p.getStateInformation (saved);
    picker->setSelectedId (static_cast<int> (Skin::liveTrack), juce::sendNotificationSync);
    verify (Skin::liveTrack, "LiveTrack", 0xff101819, 0xff70dfc3, 0xff70dfc3);
    if (previews.isDirectory())
        writePreview (editor, previews.getChildFile ("v1-livetrack.png"));
    p.removeListener (&listener);
    check (listener.changes == 2 && listener.parameters == 0,
           "a skin change only reports non-parameter state to the host");

    LiveTrackRNNoiseProcessor second;
    juce::MemoryBlock classic;
    p.getStateInformation (classic);
    second.setStateInformation (classic.getData(), static_cast<int> (classic.getSize()));
    check (second.getEditorSkin() == Skin::liveTrack, "LiveTrack skin survives project restore before editor creation");
    const auto restore = [&] (const juce::MemoryBlock& bytes, Skin expected) {
        p.setStateInformation (bytes.getData(), static_cast<int> (bytes.getSize()));
        for (int i = 0; i < 150 && picker->getSelectedId() != static_cast<int> (expected); ++i)
        {
            juce::Thread::sleep (10);
            juce::Timer::callPendingTimersSynchronously();
        }
    };
    restore (saved, Skin::dpwim);
    verify (Skin::dpwim, "DPWIM", 0xff11171b, 0xff41c7f2, 0xff41c7f2);
    check (second.getEditorSkin() == Skin::liveTrack, "two plug-in instances keep independent colours");
    auto xml = params.createXml();
    xml->setAttribute ("editorSkin", "unknown");
    juce::MemoryBlock unknown;
    juce::AudioProcessor::copyXmlToBinary (*xml, unknown);
    restore (unknown, Skin::directPipe);
    verify (Skin::directPipe, "DirectPipe", 0xff1e1e2e, 0xff6c63ff, 0xff63cf74);
    picker->setSelectedId (static_cast<int> (Skin::dpwim), juce::sendNotificationSync);
    restore (initial, Skin::directPipe);
    p.getStateInformation (finalState);
    check (initial == finalState && picker->getText() == "DirectPipe",
           "legacy state resets the skin and round-trips without extra fields");
}

void checkInputStatus (LiveTrackRNNoiseProcessor& p, juce::Component& editor, const juce::File& previews)
{
    using Activity = ChannelRouting::Activity;
    using Phase = StartupEnvelope::Phase;
    auto* label = dynamic_cast<juce::Label*> (findControl (editor, "inputStatus"));
    check (label && label->isVisible() && label->getTooltip().isNotEmpty(),
           "input status is available in the open editor");
    auto* rearm = dynamic_cast<juce::TextButton*> (findControl (editor, "rearmStartup"));
    check (label && rearm && rearm->isVisible()
               && rearm->getTooltip().isNotEmpty() && rearm->onClick
               && rearm->getParentComponent() == label->getParentComponent()
               && ! rearm->getBounds().intersects (label->getBounds())
               && rearm->getParentComponent()->getLocalBounds().contains (rearm->getBounds()),
           "Re-arm is a separate action next to the input status");
    if (label == nullptr)
        return;

    auto& state = p.getValueTreeState();
    auto saved = state.copyState();
    const auto set = [&] (const char* id, float value) {
        auto* parameter = state.getParameter (id);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };
    const auto expect = [&] (const char* message, const char* preview = nullptr) {
        // Include a refresh even for states where the text should stay unchanged.
        for (int i = 0; i < 150 && (i < 21 || label->getText() != message); ++i)
        {
            juce::Thread::sleep (5);
            juce::Timer::callPendingTimersSynchronously();
        }
        check (label->getText() == message, message, label->getText());
        check (label->getFont().getStringWidth (message) <= label->getWidth()
                   && label->getParentComponent()->getLocalBounds().contains (label->getBounds()),
               "input status fits on one line");
        if (preview != nullptr && previews.isDirectory())
            writePreview (editor, previews.getChildFile (preview));
    };
    const auto feed = [&] (float l, float r, int n) {
        juce::AudioBuffer<float> b (2, n);
        juce::MidiBuffer midi;
        juce::FloatVectorOperations::fill (b.getWritePointer (0), l, n);
        juce::FloatVectorOperations::fill (b.getWritePointer (1), r, n);
        p.processBlock (b, midi);
        return p.getInputStatus();
    };

    p.prepareToPlay (48000.0, 512);
    set ("channelMode", 1.0f);
    set ("monoSource", 1.0f);
    set ("startup", 2.0f);
    set ("startupOnSignal", 1.0f);
    check (p.getInputStatus().phase == Phase::stopped, "no stale status on prepare");
    expect ("Stereo input");
    auto status = feed (0.0f, 0.0f, 14000);
    check (status.phase == Phase::waiting && status.signalLevel == 0 && status.startupMode == StartupEnvelope::quiet,
           "an empty pre-roll leaves Quiet armed");
    expect ("Stereo input   |   Waiting for signal", "waiting.png");
    set ("startupLevel", StartupEnvelope::minus84);
    status = feed (0.0f, -0.000001f, 9000);
    check (status.phase == Phase::waiting && status.signalLevel == StartupEnvelope::minus84,
           "quiet pre-roll leaves the peak detector armed");
    expect ("Stereo input   |   Waiting > -84 dB", "waiting-level.png");
    status = feed (0.0f, 0.25f, 6239);
    check (status.activity == Activity::right && status.phase == Phase::muted, "right only during startup mute");
    expect ("Stereo input   |   Auto R   |   Startup mute", "mute.png");
    check (feed (0.0f, 0.25f, 1).phase == Phase::fading, "fade begins exactly after the mute");
    expect ("Stereo input   |   Auto R   |   Fading in", "fade.png");
    check (feed (0.0f, 0.25f, 960).phase == Phase::complete, "fade ends after 20 ms");
    expect ("Stereo input   |   Auto R", "right.png");
    set ("startupLevel", StartupEnvelope::minus66);
    expect ("Stereo input   |   Auto R   |   Startup pending");
    set ("startupLevel", StartupEnvelope::minus84);
    check (feed (0.12f, 0.0f, 11999).activity == Activity::both, "the readout respects the 250 ms hold");
    set ("startup", 1.0f);
    expect ("Stereo input   |   Auto L+R   |   Startup pending", "pending.png");
    check (rearm && rearm->isEnabled() && rearm->getWantsKeyboardFocus() && rearm->getButtonText() == "Apply",
           "a pending change can be applied without reopening the host");
    check (feed (0.12f, 0.0f, 1).activity == Activity::left, "the previous side expires on schedule");
    set ("startup", 2.0f);
    expect ("Stereo input   |   Auto L", "left.png");
    set ("startupOnSignal", 0.0f);
    expect ("Stereo input   |   Auto L   |   Startup pending");
    set ("bypass", 1.0f);
    expect ("Stereo input   |   Bypass (dry)", "bypass.png");
    check (rearm && ! rearm->isEnabled(), "Bypass disables manual startup");
    set ("mix", 0.0f);
    set ("bypass", 0.0f);
    expect ("Stereo input   |   Auto L   |   Mix 0%", "mix-zero.png");
    check (rearm && ! rearm->isEnabled(), "zero Mix disables manual startup");
    set ("mix", 1.0f);
    p.reset();
    check (p.getInputStatus().phase == Phase::stopped, "host reset invalidates the previous readout");
    expect ("Stereo input");
    status = feed (0.0f, 0.0f, 8000);
    check (status.activity == Activity::inactive && status.signalLevel < 0 && status.phase == Phase::complete,
           "restarting applies pending Startup and forgets the old side");
    set ("monoSource", 2.0f);
    check (feed (0.25f, 0.0f, 480).activity == Activity::inactive, "manual input hides auto activity");
    expect ("Stereo input");
    if (rearm && rearm->onClick)
    {
        check (rearm->isEnabled() && rearm->getButtonText() == "Re-arm",
               "a completed start can be repeated");
        set ("startupOnSignal", 1.0f);
        expect ("Stereo input   |   Startup pending");
        juce::MemoryBlock before, after;
        p.getStateInformation (before);
        rearm->onClick();
        check (p.isStartupQueued() && ! rearm->isEnabled() && rearm->getButtonText() == "Queued",
               "Apply is one-shot while waiting for the audio callback");
        check (feed (-1.0e-6f, 0.3f, 8019).phase == Phase::waiting,
               "Apply waits for the selected side even on a running stream");
        expect ("Stereo input   |   Waiting > -84 dB");
        check (! rearm->isEnabled(), "the waiting timer is already armed");
        check (feed (0.1f, 0.0f, 6239).phase == Phase::muted
                   && feed (0.1f, 0.0f, 1).phase == Phase::fading
                   && feed (0.1f, 0.0f, 960).phase == Phase::complete,
               "Apply uses the full Quiet mute and fade");
        expect ("Stereo input");
        rearm->onClick();
        check (feed (0.0f, 0.0f, 1).phase == Phase::waiting,
               "Re-arm works without a parameter change");
        p.getStateInformation (after);
        check (before == after && p.getLatencySamples() == 1440,
               "manual startup leaves the host state and latency intact");
        feed (0.1f, 0.0f, 310);
        set ("startup", 0.0f);
        expect ("Stereo input   |   Startup pending");
        check (rearm->isEnabled() && rearm->getButtonText() == "Apply",
               "a user can explicitly end the current mute");
        rearm->onClick();
        status = feed (0.1f, 0.0f, 1);
        check (status.phase == Phase::complete && status.startupMode == StartupEnvelope::off
                   && ! p.isStartupQueued(),
               "applying Off cancels the envelope on the next block");
        expect ("Stereo input");
        check (! rearm->isEnabled(), "there is no envelope to repeat when Startup is Off");
        set ("startup", 1.0f);
        expect ("Stereo input   |   Startup pending");
        rearm->onClick();
        p.releaseResources();
        check (! p.isStartupQueued(), "teardown discards queued clicks");
        p.prepareToPlay (48000.0, 512);
    }
    set ("startup", 0.0f);
    p.reset();
    feed (0.25f, 0.0f, 80);
    set ("startupOnSignal", 1.0f);
    expect ("Stereo input");
    p.releaseResources();
    check (p.getInputStatus().phase == Phase::stopped, "release clears the last block");
    expect ("");
    check (rearm && ! rearm->isEnabled(), "stopped audio has no manual startup action");
    state.replaceState (saved);
    p.prepareToPlay (48000.0, 512);
    expect ("Stereo input");
}

} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    LiveTrackRNNoiseProcessor processor;
    check (processor.getNumPrograms() == 1 && processor.getCurrentProgram() == 0
               && processor.getProgramName (0) == "Default" && processor.getProgramName (1).isEmpty(),
           "the host sees one factory program named Default");
    check (processor.getLatencyTenthsMs() < 0, "no measured rate before preparation");
    processor.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    check (editor != nullptr, "editor created");
    if (editor == nullptr)
        return 1;

    const bool showStatuses = argc == 3 && juce::String::fromUTF8 (argv[1]) == "--status";
    const auto previews = showStatuses ? juce::File (juce::String::fromUTF8 (argv[2])) : juce::File{};
    check (! showStatuses || previews.isDirectory(), "status preview directory exists when requested");
    checkSkins (processor, *editor, previews);
    checkDefaultsAndRestore (processor, *editor);
    checkChannelSelector (processor, *editor);
    checkChannelAudio();
    checkAutomaticSource();
    checkAutoLevel();
    checkStartup();
    checkStartupLatency();
    checkLateStart();
    checkFirstSignal();
    checkStartupLevel();
    checkManualStartup();
    checkInputStatus (processor, *editor, previews);

    auto* latency = dynamic_cast<juce::Label*> (findControl (*editor, "reportedLatency"));
    auto* bypass = dynamic_cast<juce::ToggleButton*> (findControl (*editor, "bypass"));
    check (latency != nullptr && latency->getText() == "Latency 30.0 ms"
               && latency->getTooltip().isNotEmpty() && processor.getLatencySamples() == 1440,
           "active 48 kHz latency shown");
    check (bypass != nullptr && bypass->getTooltip().isNotEmpty()
               && latency != nullptr && ! latency->getBounds().intersects (bypass->getBounds()),
           "bypass help and independent latency readout");

    auto* combo = dynamic_cast<juce::ComboBox*> (findControl (*editor, "model"));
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
        writePreview (*editor, juce::File (juce::String::fromUTF8 (argv[1])));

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
    auto* notice = dynamic_cast<juce::Label*> (findControl (*editor, "preparationNotice"));
    const auto initialSize = editor->getLocalBounds();
    const auto waitForNotice = [&] (juce::StringRef expected)
    {
        for (int i = 0; i < 150 && notice != nullptr; ++i)
        {
            if (notice->isVisible() && notice->getText().contains (expected))
                return true;
            juce::Thread::sleep (10);
            juce::Timer::callPendingTimersSynchronously();
        }
        return false;
    };
    auto* skinPicker = findControl (*editor, "editorSkin");
    processor.prepareToPlay (0.0, 128);
    check (! processor.hasRetrainedModel() && waitForNotice ("Output muted")
               && skinPicker != nullptr && ! skinPicker->isVisible()
               && ! combo->isItemEnabled (2) && combo->getSelectedId() == 2
               && editor->getLocalBounds().contains (notice->getBounds()) && ! notice->getBounds().isEmpty(),
           "an open editor reports failed preparation without changing the selected model");
    processor.getBypassParameter()->setValueNotifyingHost (1.0f);
    check (waitForNotice ("Bypass sends the dry input"), "preparation warning identifies explicit Bypass");
    processor.getBypassParameter()->setValueNotifyingHost (0.0f);
    processor.prepareToPlay (44100.0, 256);
    for (int i = 0; i < 150 && notice != nullptr && notice->isVisible(); ++i)
    {
        juce::Thread::sleep (10);
        juce::Timer::callPendingTimersSynchronously();
    }
    check (processor.hasRetrainedModel() && notice != nullptr && ! notice->isVisible()
               && skinPicker != nullptr && skinPicker->isVisible()
               && combo->getSelectedId() == 2 && combo->isItemEnabled (2)
               && initialSize == editor->getLocalBounds(),
           "preparing again restores the LiveTrack choice without resizing the editor");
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
