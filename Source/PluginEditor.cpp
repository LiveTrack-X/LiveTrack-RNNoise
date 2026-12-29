// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#include "PluginEditor.h"

#include <initializer_list>

namespace livetrack_rnnoise {

namespace {
// Colors are per editor. No global look-and-feel changes can reach the host.
using Skin = LiveTrackRNNoiseProcessor::Skin;

struct Palette
{
    juce::Colour background, surface, well, border;
    juce::Colour ink, secondary, accent, warning;
    juce::Colour track, thumb, tick;
};

const Palette& paletteFor (Skin skin)
{
    // Keep text brighter than the DirectPipe slider blue on small displays.
    static const Palette directPipe {
        juce::Colour (0xff1e1e2e), juce::Colour (0xff2a2a40), juce::Colour (0xff151528), juce::Colour (0xff484866),
        juce::Colour (0xffefeff6), juce::Colour (0xffbbbbd1), juce::Colour (0xffb6b2ff), juce::Colour (0xffffc05c),
        juce::Colour (0xff6c63ff), juce::Colour (0xff938dff), juce::Colour (0xff63cf74)
    };
    static const Palette dpwim {
        juce::Colour (0xff11171b), juce::Colour (0xff182126), juce::Colour (0xff1d272d), juce::Colour (0xff4a555c),
        juce::Colour (0xffeef3f5), juce::Colour (0xffb7c0c5), juce::Colour (0xff41c7f2), juce::Colour (0xffffa726),
        juce::Colour (0xff41c7f2), juce::Colour (0xff41c7f2), juce::Colour (0xff41c7f2)
    };
    static const Palette liveTrack {
        juce::Colour (0xff101819), juce::Colour (0xff192425), juce::Colour (0xff121d1e), juce::Colour (0xff344647),
        juce::Colour (0xfff0f7f6), juce::Colour (0xffacbfbd), juce::Colour (0xff70dfc3), juce::Colour (0xffffc581),
        juce::Colour (0xff70dfc3), juce::Colour (0xff70dfc3), juce::Colour (0xff70dfc3)
    };
    switch (skin)
    {
        case Skin::dpwim:     return dpwim;
        case Skin::liveTrack: return liveTrack;
        default:              return directPipe;
    }
}

constexpr int inset = 16;
constexpr int fieldHeight = 43;

template <typename Control>
void describe (Control& control, const char* help)
{
    control.setTooltip (help);
    control.setDescription (help);
}

void styleLabel (juce::Label& label, const juce::String& text, float size, int style = juce::Font::plain)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (juce::Font (size, style));
    label.setBorderSize ({});
    label.setInterceptsMouseClicks (false, false);
}

void layoutFields (juce::Rectangle<int> row, std::initializer_list<juce::Component*> fields)
{
    constexpr int gap = 16;
    const auto count = static_cast<int> (fields.size());
    const int width = (row.getWidth() - gap * (count - 1)) / count;

    for (auto* field : fields)
    {
        field->setBounds (row.removeFromLeft (width));
        row.removeFromLeft (gap);
    }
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

LiveTrackRNNoiseEditor::Panel::Panel (const char* title, const char* id)
{
    setComponentID (id);
    styleLabel (heading, title, 16.0f, juce::Font::bold);
    addAndMakeVisible (heading);
}

void LiveTrackRNNoiseEditor::Panel::setColours (juce::Colour panel, juce::Colour line, juce::Colour text)
{
    surface = panel;
    border = line;
    heading.setColour (juce::Label::textColourId, text);
}

void LiveTrackRNNoiseEditor::Panel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (surface);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (border);
    g.drawRoundedRectangle (bounds, 10.0f, 1.0f);
    g.drawHorizontalLine (41, static_cast<float> (inset), bounds.getRight() - inset);
}

void LiveTrackRNNoiseEditor::Panel::resized()
{
    heading.setBounds (getLocalBounds().reduced (inset, 0).removeFromTop (41));
}

LiveTrackRNNoiseEditor::SliderField::SliderField (ParameterState& state, const char* id,
                                                const char* title, const char* help)
{
    styleLabel (caption, title, 13.0f);
    slider.setName (title);
    slider.setComponentID (id);
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 68, 25);
    const auto unit = state.getParameter (id)->getLabel();
    if (unit.isNotEmpty())
        slider.setTextValueSuffix (" " + unit);

    describe (slider, help);

    addAndMakeVisible (caption);
    addAndMakeVisible (slider);
    attachment = std::make_unique<ParameterState::SliderAttachment> (state, id, slider);

    if (unit == "%")
    {
        // The editor uses percentage points, including values from 0 to 1%.
        slider.valueFromTextFunction = [] (const juce::String& text) {
            return text.getDoubleValue() / 100.0;
        };
        slider.textFromValueFunction = [] (double value) {
            return juce::String (value * 100.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        };
        slider.updateText();
    }
}

void LiveTrackRNNoiseEditor::SliderField::resized()
{
    auto area = getLocalBounds();
    caption.setBounds (area.removeFromTop (16));
    slider.setBounds (area);
}

LiveTrackRNNoiseEditor::LiveTrackRNNoiseEditor (LiveTrackRNNoiseProcessor& processor)
    : AudioProcessorEditor (&processor),
      mix (processor.getValueTreeState(), "mix", "Mix",
           "Use 100% for typing. If your voice sounds weak, try 97%. Some original noise returns."),
      attenuationLimit (processor.getValueTreeState(), "attenuationLimit", "Attenuation Limit",
                        "MAX lets the model suppress each band without a cap. It cannot guarantee silence."),
      threshold (processor.getValueTreeState(), "vadThreshold", "Threshold",
                 "Voice confidence needed to open the gate. Lower it if quiet words are cut off."),
      grace (processor.getValueTreeState(), "vadGracePeriod", "Grace Period",
             "How long the gate stays open after speech. Increase it to keep the ends of words."),
      gateFloor (processor.getValueTreeState(), "gateFloor", "Closed Level",
                 "Output level when the gate is closed. More negative values make pauses quieter."),
      attack (processor.getValueTreeState(), "gateAttack", "Attack",
              "How quickly the gate opens. Shorter times preserve the beginning of words."),
      release (processor.getValueTreeState(), "gateRelease", "Release",
               "How slowly the gate closes after the grace period. Longer times soften the fade."),
      retro (processor.getValueTreeState(), "vadRetroactiveGracePeriod", "Lookahead",
             "Opens the gate before detected voice. Adds the same amount of latency while the gate is enabled.")
{
    setLookAndFeel (&theme);

    styleLabel (titleLabel, "LiveTrack RNNoise", 26.0f, juce::Font::bold);
    styleLabel (latencyLabel, {}, 13.0f);
    latencyLabel.setComponentID ("reportedLatency");
    latencyLabel.setJustificationType (juce::Justification::centredRight);
    latencyLabel.setInterceptsMouseClicks (true, false);
    describe (latencyLabel, "Delay reported to the host, including active lookahead. Hardware and host buffers add their own delay.");
    bypassButton.setComponentID ("bypass");
    describe (bypassButton, "Listen to the unprocessed input. The denoiser keeps running in the background.");
    styleLabel (modelLabel, "Model", 13.0f);
    styleLabel (footerLabel, juce::String ("Created by LiveTrack   |   v") + JucePlugin_VersionString, 12.0f);
    styleLabel (skinLabel, "Skin", 13.0f);
    skinCombo.setName ("Skin");
    skinCombo.setComponentID ("editorSkin");
    skinCombo.addItem ("DirectPipe", static_cast<int> (Skin::directPipe));
    skinCombo.addItem ("DPWIM", static_cast<int> (Skin::dpwim));
    skinCombo.addItem ("LiveTrack", static_cast<int> (Skin::liveTrack));
    describe (skinCombo, "Editor colours for this instance. Saved with the project. Does not change the sound.");
    skinCombo.onChange = [this] {
        if (skinCombo.getSelectedItemIndex() < 0)
        {
            skinCombo.setSelectedId (static_cast<int> (displayedSkin), juce::dontSendNotification);
            return;
        }
        const auto skin = static_cast<Skin> (skinCombo.getSelectedId());
        applySkin (skin);
        static_cast<LiveTrackRNNoiseProcessor&> (this->processor).setEditorSkin (skin);
    };
    styleLabel (updateStatusLabel, "Checking for updates...", 12.0f);
    updateStatusLabel.setJustificationType (juce::Justification::centredRight);

    for (auto* component : std::initializer_list<juce::Component*> {
             &titleLabel, &latencyLabel, &bypassButton, &denoisePanel, &gatePanel,
             &footerLabel, &skinLabel, &skinCombo, &updateStatusLabel })
        addAndMakeVisible (*component);

    for (auto* component : std::initializer_list<juce::Component*> { &modelField, &mix, &attenuationLimit })
        denoisePanel.addAndMakeVisible (*component);

    styleLabel (channelLabel, {}, 13.0f);
    styleLabel (modeLabel, "Channel Mode", 13.0f);
    styleLabel (sourceLabel, "Mono Source", 13.0f);
    styleLabel (autoLabel, "Auto Level", 13.0f);
    styleLabel (startupLabel, "Startup", 13.0f);
    channelLabel.setComponentID ("inputStatus");
    channelLabel.setInterceptsMouseClicks (true, false);
    describe (channelLabel, "Host input and recent Auto L/R activity. Both sides use their average. Apply a pending Startup change here or restart host audio.");
    channelLabel.setJustificationType (juce::Justification::centredRight);
    denoisePanel.addAndMakeVisible (channelLabel);
    rearmButton.setComponentID ("rearmStartup");
    rearmButton.setTitle ("Re-arm Startup");
    rearmButton.setWantsKeyboardFocus (true);
    describe (rearmButton, "Apply the selected Startup settings on the next audio block. Soft and Quiet mute the output again. Use before speaking. The model keeps running.");
    rearmButton.onClick = [this, &processor] {
        processor.requestStartup();
        refreshChannelControls();
    };
    denoisePanel.addAndMakeVisible (rearmButton);
    denoisePanel.addAndMakeVisible (channelField);
    denoisePanel.addAndMakeVisible (sourceField);
    denoisePanel.addAndMakeVisible (startupField);
    channelField.setComponentID ("channelMode");
    channelField.addAndMakeVisible (modeLabel);
    sourceField.addAndMakeVisible (sourceLabel);
    sourceField.addAndMakeVisible (sourceCombo);
    sourceField.addChildComponent (autoLabel);
    sourceField.addChildComponent (autoCombo);
    startupField.addAndMakeVisible (startupLabel);
    startupField.addAndMakeVisible (startupCombo);
    startupField.addChildComponent (levelCombo);
    startupField.addAndMakeVisible (onSignalButton);
    onSignalButton.setComponentID ("startupOnSignal");
    onSignalButton.setTitle ("Start on first input signal");
    onSignalButton.setWantsKeyboardFocus (true);
    describe (onSignalButton, "Wait for the first signal above the selected level. Quiet also mutes the first 100 ms. A fast first word can be lost.");
    levelCombo.setComponentID ("startupLevel");
    levelCombo.setName ("Startup Level");
    describe (levelCombo, "Any starts on the first non-zero sample. Select a peak level in dBFS to ignore faint noise. The output stays muted until the selected input exceeds it. Try -84 dB first. This runs once per start.");
    autoCombo.setComponentID ("autoLevel");
    autoCombo.setName ("Auto Level");
    describe (autoCombo, "Auto L/R detects each input above this peak level in dBFS. If noise on an unused input lights up both sides, try -84 dB. Inputs stay active for 250 ms. This does not mute quiet audio.");
    sourceCombo.setComponentID ("monoSource");
    sourceCombo.setName ("Mono Source");
    startupCombo.setComponentID ("startup");
    startupCombo.setName ("Startup");
    describe (sourceCombo, "Average uses half of each input. Auto L/R keeps a single active input at full level. Left or Right selects one input.");
    describe (startupCombo, "Soft fades in for 1 ms after the reported delay. Quiet adds 100 ms of silence and a 20 ms fade. Off preserves the onset. Use Apply to change a running stream or wait for the next audio start.");
    for (auto* button : { &monoButton, &stereoButton })
    {
        button->setClickingTogglesState (true);
        button->setRadioGroupId (1, juce::dontSendNotification);
        button->setWantsKeyboardFocus (true);
        channelField.addAndMakeVisible (*button);
    }
    monoButton.setComponentID ("channelMono");
    stereoButton.setComponentID ("channelStereo");
    monoButton.setTitle ("Mono processing");
    stereoButton.setTitle ("Stereo processing");
    monoButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    stereoButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    describe (monoButton, "Choose the Mono Source before denoising and send the same signal to both outputs. Mono tracks stay mono.");
    describe (stereoButton, "Keep left and right separate with a linked voice gate. Mono tracks stay mono.");

    modelCombo.setName ("Model");
    modelCombo.setComponentID ("model");
    describe (modelCombo, "LiveTrack uses retrained speech and singing weights. Original selects the stock RNNoise model.");
    modelField.addAndMakeVisible (modelLabel);
    modelField.addAndMakeVisible (modelCombo);

    vadGateButton.setClickingTogglesState (true);
    vadGateButton.setComponentID ("vadGate");
    vadGateButton.setTitle ("Enable VAD Gate");
    describe (vadGateButton, "Lower the output between phrases. Turning this off keeps noise suppression active and removes lookahead.");
    gatePanel.addAndMakeVisible (vadGateButton);
    gatePanel.addAndMakeVisible (gateControls);
    for (auto* field : { &threshold, &grace, &gateFloor, &attack, &release, &retro })
        gateControls.addAndMakeVisible (*field);

    auto& state = processor.getValueTreeState();
    auto& model = static_cast<juce::AudioParameterChoice&> (*state.getParameter ("model"));
    modelCombo.addItemList (model.choices, 1);
    modelAttachment = std::make_unique<ParameterState::ComboBoxAttachment> (state, "model", modelCombo);
    bypassAttachment = std::make_unique<ParameterState::ButtonAttachment> (state, "bypass", bypassButton);

    auto& source = static_cast<juce::AudioParameterChoice&> (*state.getParameter ("monoSource"));
    auto& startup = static_cast<juce::AudioParameterChoice&> (*state.getParameter ("startup"));
    sourceCombo.addItemList (source.choices, 1);
    const auto& detection = static_cast<juce::AudioParameterChoice&> (*state.getParameter ("autoLevel"));
    autoCombo.addItemList (detection.choices, 1);
    sourceCombo.onChange = [this] { layoutSourceControls(); };
    autoAttachment = std::make_unique<ParameterState::ComboBoxAttachment> (state, "autoLevel", autoCombo);
    startupCombo.addItemList (startup.choices, 1);
    const auto& level = static_cast<juce::AudioParameterChoice&> (*state.getParameter ("startupLevel"));
    levelCombo.addItemList (level.choices, 1);
    sourceAttachment = std::make_unique<ParameterState::ComboBoxAttachment> (state, "monoSource", sourceCombo);
    startupCombo.onChange = [this] { layoutStartupControls(); };
    onSignalButton.onClick = [this] { layoutStartupControls(); };
    startupAttachment = std::make_unique<ParameterState::ComboBoxAttachment> (state, "startup", startupCombo);
    onSignalAttachment = std::make_unique<ParameterState::ButtonAttachment> (state, "startupOnSignal", onSignalButton);
    levelAttachment = std::make_unique<ParameterState::ComboBoxAttachment> (state, "startupLevel", levelCombo);
    layoutStartupControls();

    channelAttachment = std::make_unique<juce::ParameterAttachment> (
        *state.getParameter ("channelMode"),
        [this] (float value) {
            monoButton.setToggleState (value > 0.5f, juce::dontSendNotification);
            stereoButton.setToggleState (value <= 0.5f, juce::dontSendNotification);
            refreshChannelControls();
        }, state.undoManager);
    monoButton.onClick = [this] {
        if (monoButton.getToggleState())
            channelAttachment->setValueAsCompleteGesture (1.0f);
    };
    stereoButton.onClick = [this] {
        if (stereoButton.getToggleState())
            channelAttachment->setValueAsCompleteGesture (0.0f);
    };
    channelAttachment->sendInitialUpdate();

    styleLabel (noteLabel, {}, 13.0f);
    noteLabel.setComponentID ("preparationNotice");
    addChildComponent (noteLabel);

    gateAttachment = std::make_unique<juce::ParameterAttachment> (
        *state.getParameter ("vadGate"),
        [this] (float value) { updateGateControls (value > 0.5f); }, state.undoManager);
    vadGateButton.onClick = [this] {
        gateAttachment->setValueAsCompleteGesture (vadGateButton.getToggleState() ? 1.0f : 0.0f);
    };
    gateAttachment->sendInitialUpdate();

    applySkin (processor.getEditorSkin());
    setSize (604, 450);
    timerCallback();
    startTimerHz (10);
    updateChecker.startThread();
}

LiveTrackRNNoiseEditor::~LiveTrackRNNoiseEditor()
{
    stopTimer();
    updateChecker.signalThreadShouldExit();
    updateChecker.stopThread (6000);
    setLookAndFeel (nullptr);
}

void LiveTrackRNNoiseEditor::applySkin (LiveTrackRNNoiseProcessor::Skin skin)
{
    displayedSkin = skin;
    skinCombo.setSelectedId (static_cast<int> (skin), juce::dontSendNotification);
    const auto& p = paletteFor (skin);
    theme.setColour (juce::Label::textColourId, p.secondary);
    theme.setColour (juce::Slider::backgroundColourId, skin == Skin::directPipe ? p.well : p.border);
    theme.setColour (juce::Slider::trackColourId, p.track);
    theme.setColour (juce::Slider::thumbColourId, p.thumb);
    theme.setColour (juce::Slider::textBoxTextColourId, p.ink);
    theme.setColour (juce::Slider::textBoxBackgroundColourId, p.well);
    theme.setColour (juce::Slider::textBoxOutlineColourId, p.border);
    theme.setColour (juce::ComboBox::backgroundColourId, p.well);
    theme.setColour (juce::ComboBox::textColourId, p.ink);
    theme.setColour (juce::ComboBox::arrowColourId, p.accent);
    theme.setColour (juce::ComboBox::outlineColourId, p.border);
    theme.setColour (juce::ComboBox::focusedOutlineColourId, p.accent);
    theme.setColour (juce::PopupMenu::backgroundColourId, p.surface);
    theme.setColour (juce::PopupMenu::textColourId, p.ink);
    theme.setColour (juce::PopupMenu::highlightedBackgroundColourId, p.accent);
    theme.setColour (juce::PopupMenu::highlightedTextColourId, p.well);
    theme.setColour (juce::TextButton::buttonColourId, p.well);
    theme.setColour (juce::TextButton::buttonOnColourId, p.thumb);
    theme.setColour (juce::TextButton::textColourOffId, p.ink);
    theme.setColour (juce::TextButton::textColourOnId, p.background);
    theme.setColour (juce::ToggleButton::textColourId, p.ink);
    theme.setColour (juce::ToggleButton::tickColourId, p.tick);
    theme.setColour (juce::ToggleButton::tickDisabledColourId, p.secondary);
    theme.setColour (juce::TooltipWindow::backgroundColourId, p.surface);
    theme.setColour (juce::TooltipWindow::textColourId, p.ink);
    theme.setColour (juce::TooltipWindow::outlineColourId, p.border);
    theme.setColour (juce::TextEditor::highlightColourId, p.thumb);
    theme.setColour (juce::TextEditor::highlightedTextColourId, p.background);
    theme.setColour (juce::TextEditor::focusedOutlineColourId, p.accent);
    bypassButton.setColour (juce::ToggleButton::tickColourId, p.warning);
    titleLabel.setColour (juce::Label::textColourId, p.ink);
    latencyLabel.setColour (juce::Label::textColourId, p.accent);
    noteLabel.setColour (juce::Label::textColourId, p.warning);
    for (auto* panel : { &denoisePanel, &gatePanel })
        panel->setColours (p.surface, p.border, p.ink);

    // JUCE sliders and combo boxes cache their child labels' colours.
    sendLookAndFeelChange();
    refreshChannelControls();
    repaint();
}

void LiveTrackRNNoiseEditor::refreshChannelControls()
{
    const auto& p = paletteFor (displayedSkin);
    const auto& owner = static_cast<LiveTrackRNNoiseProcessor&> (processor);
    const bool single = owner.hasMonoInput();
    const bool selectable = ! single && monoButton.getToggleState();
    sourceField.setEnabled (selectable);
    if (autoCombo.isVisible() != (selectable && sourceCombo.getSelectedItemIndex() == ChannelRouting::automatic))
        layoutSourceControls();
    const auto status = owner.getInputStatus();
    const int level = onSignalButton.getToggleState() ? levelCombo.getSelectedItemIndex() : -1;
    using Phase = StartupEnvelope::Phase;
    using Activity = ChannelRouting::Activity;
    const bool ready = status.phase != Phase::stopped && owner.hasWetMix() && ! bypassButton.getToggleState();
    const bool pending = ready && (startupCombo.getSelectedItemIndex() != status.startupMode
                                || (status.startupMode != StartupEnvelope::off && level != status.signalLevel));
    const bool queued = owner.isStartupQueued();
    rearmButton.setEnabled (ready && ! queued
                            && (pending || (status.phase == Phase::complete && status.startupMode != StartupEnvelope::off)));
    rearmButton.setButtonText (queued ? "Queued" : (pending ? "Apply" : "Re-arm"));
    rearmButton.setColour (juce::TextButton::buttonColourId, pending ? p.warning : p.well);
    rearmButton.setColour (juce::TextButton::textColourOffId, pending ? p.background : p.ink);
    juce::String hint = single ? "Mono input" : (owner.getLatencyTenthsMs() >= 0 ? "Stereo input" : "");
    auto colour = p.secondary;
    if (hint.isNotEmpty() && bypassButton.getToggleState())
    {
        hint += "   |   Bypass (dry)";
        colour = p.warning;
    }
    else if (status.phase != Phase::stopped)
    {
        if (selectable && sourceCombo.getSelectedItemIndex() == ChannelRouting::automatic)
        {
            switch (status.activity)
            {
                case Activity::left:     hint += "   |   Auto L"; break;
                case Activity::right:    hint += "   |   Auto R"; break;
                case Activity::both:     hint += "   |   Auto L+R"; break;
                case Activity::inactive: break;
            }
            if (status.activity != Activity::inactive)
                colour = p.accent;
        }

        if (! owner.hasWetMix())
        {
            hint += "   |   Mix 0%";
            colour = p.warning;
        }
        else if (pending)
        {
            hint += "   |   Startup pending";
            colour = p.warning;
        }
        else if (status.phase == Phase::waiting)
            hint += level > 0 ? "   |   Waiting > " + levelCombo.getText() : juce::String ("   |   Waiting for signal");
        else if (status.phase == Phase::muted)
            hint += "   |   Startup mute";
        else if (status.phase == Phase::fading)
            hint += "   |   Fading in";
    }

    if (colour != channelLabel.findColour (juce::Label::textColourId))
        channelLabel.setColour (juce::Label::textColourId, colour);
    channelLabel.setText (hint, juce::dontSendNotification);
}

void LiveTrackRNNoiseEditor::refreshPreparationNotice()
{
    using Issue = LiveTrackRNNoiseProcessor::PreparationIssue;
    const auto issue = static_cast<LiveTrackRNNoiseProcessor&> (processor).getPreparationIssue();
    const bool show = issue != Issue::none;
    const bool available = ! show;
    if (modelCombo.isItemEnabled (2) != available)
        modelCombo.setItemEnabled (2, available);

    // Reuse the footer so the host does not need to resize an open editor.
    footerLabel.setVisible (! show);
    skinLabel.setVisible (! show);
    skinCombo.setVisible (! show);
    updateStatusLabel.setVisible (! show);
    noteLabel.setVisible (show);
    if (! show)
        return;

    juce::String message;
    if (issue == Issue::unsupportedRate)
        message = "Unsupported sample rate. Use 8 to 192 kHz.";
    else if (issue == Issue::engineFailure)
        message = "Audio engine unavailable. Restart audio to retry.";
    else
        message = "LiveTrack unavailable.";

    if (bypassButton.getToggleState())
        message += " Bypass sends the dry input.";
    else if (issue == Issue::missingModel)
        message += modelCombo.getSelectedId() == 1 ? " Original is active." : " Muted. Select Original or restart audio.";
    else
        message += " Output muted.";
    noteLabel.setText (message, juce::dontSendNotification);
}

void LiveTrackRNNoiseEditor::timerCallback()
{
    const auto skin = static_cast<LiveTrackRNNoiseProcessor&> (processor).getEditorSkin();
    if (skin != displayedSkin)
        applySkin (skin);
    refreshPreparationNotice();
    refreshChannelControls();
    const int value = static_cast<LiveTrackRNNoiseProcessor&> (processor).getLatencyTenthsMs();
    if (value == displayedLatency)
        return;
    displayedLatency = value;
    const auto text = value < 0 ? juce::String ("Latency --")
                                : "Latency " + juce::String (value / 10.0, 1) + " ms";
    latencyLabel.setText (text, juce::dontSendNotification);
}

void LiveTrackRNNoiseEditor::setUpdateStatus (const juce::String& text)
{
    updateStatusLabel.setText (text, juce::dontSendNotification);
}

void LiveTrackRNNoiseEditor::updateGateControls (bool enabled)
{
    vadGateButton.setToggleState (enabled, juce::dontSendNotification);
    gateControls.setEnabled (enabled);
}

void LiveTrackRNNoiseEditor::paint (juce::Graphics& g)
{
    g.fillAll (paletteFor (displayedSkin).background);
}

void LiveTrackRNNoiseEditor::layoutSourceControls()
{
    const bool show = sourceField.isEnabled() && sourceCombo.getSelectedItemIndex() == ChannelRouting::automatic;
    autoCombo.setVisible (show);
    autoLabel.setVisible (show);

    auto row = sourceField.getLocalBounds();
    if (row.isEmpty())
        return;

    if (show)
    {
        auto right = row.removeFromRight (92);
        autoLabel.setBounds (right.removeFromTop (16));
        autoCombo.setBounds (right.reduced (0, 1));
        row.removeFromRight (6);
    }
    sourceLabel.setBounds (row.removeFromTop (16));
    sourceCombo.setBounds (row.reduced (0, 1));
}

void LiveTrackRNNoiseEditor::layoutStartupControls()
{
    const bool available = startupCombo.getSelectedItemIndex() != StartupEnvelope::off;
    onSignalButton.setEnabled (available);
    const bool showLevel = available && onSignalButton.getToggleState();
    if (levelCombo.isVisible() != showLevel)
    {
        // Only the visible labels change. Leave choice indices, saved
        // values and the full host parameter text intact.
        const int selected = startupCombo.getSelectedId();
        startupCombo.changeItemText (StartupEnvelope::soft + 1, showLevel ? "Soft" : "Soft (1 ms)");
        startupCombo.changeItemText (StartupEnvelope::quiet + 1, showLevel ? "Quiet" : "Quiet (120 ms)");
        startupCombo.setSelectedId (selected, juce::dontSendNotification);
        levelCombo.setVisible (showLevel);
    }

    if (startupField.getWidth() == 0)
        return;

    auto row = startupField.getLocalBounds().withTrimmedTop (16).reduced (0, 1);
    if (showLevel)
    {
        levelCombo.setBounds (row.removeFromRight (89));
        row.removeFromRight (4);
    }
    startupCombo.setBounds (row);
}

void LiveTrackRNNoiseEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    auto header = area.removeFromTop (44);
    bypassButton.setBounds (header.removeFromRight (92).reduced (0, 6));
    header.removeFromRight (20);
    latencyLabel.setBounds (header.removeFromRight (136));
    titleLabel.setBounds (header);
    area.removeFromTop (14);

    denoisePanel.setBounds (area.removeFromTop (155));
    auto denoiseFields = denoisePanel.getLocalBounds().reduced (inset, 0);
    auto status = denoiseFields.removeFromTop (41).removeFromRight (370);
    rearmButton.setBounds (status.removeFromRight (71).withSizeKeepingCentre (71, 25));
    status.removeFromRight (9);
    channelLabel.setBounds (status);
    denoiseFields.removeFromTop (8);
    layoutFields (denoiseFields.removeFromTop (fieldHeight), { &modelField, &mix, &attenuationLimit });
    denoiseFields.removeFromTop (7);
    auto inputs = denoiseFields.removeFromTop (fieldHeight);
    channelField.setBounds (inputs.removeFromLeft (136));
    startupField.setBounds (inputs.removeFromRight (166));
    sourceField.setBounds (inputs.reduced (16, 0));

    auto modelArea = modelField.getLocalBounds();
    modelLabel.setBounds (modelArea.removeFromTop (16));
    modelCombo.setBounds (modelArea.reduced (0, 1));
    layoutSourceControls();
    auto startupArea = startupField.getLocalBounds();
    auto startupTitle = startupArea.removeFromTop (16);
    onSignalButton.setBounds (startupTitle.removeFromRight (86).withHeight (17));
    startupLabel.setBounds (startupTitle);
    layoutStartupControls();

    auto modes = channelField.getLocalBounds();
    modeLabel.setBounds (modes.removeFromTop (16));
    modes.reduce (0, 1);
    monoButton.setBounds (modes.removeFromLeft (modes.getWidth() / 2));
    stereoButton.setBounds (modes);

    area.removeFromTop (12);
    gatePanel.setBounds (area.removeFromTop (154));
    auto gateArea = gatePanel.getLocalBounds().reduced (inset, 0);
    vadGateButton.setBounds (gateArea.removeFromTop (41).removeFromRight (92).reduced (0, 6));
    gateArea.removeFromTop (8);
    gateControls.setBounds (gateArea);
    auto gateFields = gateControls.getLocalBounds();
    layoutFields (gateFields.removeFromTop (fieldHeight), { &threshold, &grace, &gateFloor });
    gateFields.removeFromTop (7);
    layoutFields (gateFields.removeFromTop (fieldHeight), { &attack, &release, &retro });

    area.removeFromTop (10);
    auto footer = area.removeFromTop (21);
    noteLabel.setBounds (footer);
    updateStatusLabel.setBounds (footer.removeFromRight (200));
    footerLabel.setBounds (footer.removeFromLeft (191));
    auto selector = footer.withSizeKeepingCentre (154, 24);
    skinLabel.setBounds (selector.removeFromLeft (33));
    skinCombo.setBounds (selector);
}

} // namespace livetrack_rnnoise
