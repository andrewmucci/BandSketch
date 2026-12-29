#include "SmartControlsPanel.h"
#include "Theme.h"
#include "KeyFinder.h"
#include "TrackColours.h"

namespace
{
    constexpr int firstTrackId = 1000; // in the Presets menu
    constexpr int titleWidth = 300;   // lines up with the track headers above

    // Starting points. Knob order: Warmth, Brightness, Punch, Drive, Echo, Space.
    // (Warmth and Brightness: 0.5 = no change.)
    struct Preset
    {
        const char* name;
        TrackEffects::KnobValues knobs;
    };

    const Preset vocalPresets[] =
    {
        { "Clean Vocal",   { 0.45f, 0.60f, 0.35f, 0.00f, 0.00f, 0.15f } },
        { "Warm Vocal",    { 0.65f, 0.45f, 0.40f, 0.10f, 0.00f, 0.20f } },
        { "Radio Voice",   { 0.20f, 0.75f, 0.60f, 0.35f, 0.00f, 0.00f } },
        { "Echo Vocal",    { 0.50f, 0.60f, 0.35f, 0.00f, 0.45f, 0.25f } },
        { "Big Hall",      { 0.50f, 0.55f, 0.30f, 0.00f, 0.10f, 0.65f } },
    };

    const Preset instrumentPresets[] =
    {
        { "Intimate Piano",     { 0.60f, 0.40f, 0.20f, 0.00f, 0.00f, 0.15f } },
        { "Concert Hall Piano", { 0.50f, 0.55f, 0.15f, 0.00f, 0.00f, 0.55f } },
        { "Lo-fi Keys",         { 0.70f, 0.15f, 0.40f, 0.45f, 0.15f, 0.20f } },
        // Acoustic guitar through a microphone. A mic close to the guitar picks up
        // extra boom, so Warmth is a touch below neutral (0.5) on the strummed one.
        { "Strummed Acoustic",     { 0.42f, 0.62f, 0.40f, 0.00f, 0.00f, 0.18f } }, // clear, even strums, small room
        { "Fingerpicked Acoustic", { 0.52f, 0.58f, 0.30f, 0.00f, 0.00f, 0.28f } }, // fuller, gentle, more space
        { "Gritty Guitar",      { 0.55f, 0.60f, 0.50f, 0.60f, 0.10f, 0.15f } },
        { "Punchy Drums",       { 0.55f, 0.60f, 0.80f, 0.15f, 0.00f, 0.10f } },
    };

    constexpr int numVocalPresets = (int) std::size (vocalPresets);
}

SmartControlsPanel::SmartControlsPanel()
{
    const auto defaults = TrackEffects::getDefaults();

    for (int i = 0; i < TrackEffects::numKnobs; ++i)
    {
        auto& knob = knobs[(size_t) i];
        addAndMakeVisible (knob);
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); // drag up/down (or left/right) to turn
        knob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        knob.setRange (0.0, 1.0);
        knob.setDoubleClickReturnValue (true, defaults[(size_t) i]); // double-click = back to normal
        knob.setWantsKeyboardFocus (false);

        knob.onValueChange = [this, i]
        {
            if (shownEffects != nullptr)
            {
                shownEffects->setKnob (i, (float) knobs[(size_t) i].getValue());
                if (onKnobChanged)
                    onKnobChanged();
            }
        };
    }

    // Pitch Correction: pulls sung notes towards the nearest note. Shows how much
    // (0-100%) while you turn it.
    addChildComponent (pitchKnob);
    pitchKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    pitchKnob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    pitchKnob.setRange (0.0, 1.0, 0.01);
    pitchKnob.setDoubleClickReturnValue (true, 0.0); // double-click = off
    pitchKnob.setWantsKeyboardFocus (false);
    pitchKnob.textFromValueFunction = [] (double value) { return value <= 0.0 ? juce::String ("Off") : juce::String (juce::roundToInt (value * 100.0)) + "%"; };
    pitchKnob.setPopupDisplayEnabled (true, true, this);
    pitchKnob.setTooltip ("Pitch Correction: pulls the notes you sing to the nearest note.\n"
                          "A little sounds natural; all the way gives the robotic \"auto-tune\" sound.");
    pitchKnob.onValueChange = [this]
    {
        if (shownPitchCorrection != nullptr)
        {
            shownPitchCorrection->store ((float) pitchKnob.getValue());
            if (onKnobChanged)
                onKnobChanged();
        }
    };

    // Limit to key: only pull to notes in the song's key (set at the top, next to TIME).
    addChildComponent (limitToKeyButton);
    limitToKeyButton.setWantsKeyboardFocus (false);
    limitToKeyButton.setTooltip ("On: notes are only pulled to notes in the song's key, so a note sung\n"
                                 "between two isn't sent to one that doesn't belong in the song.\n"
                                 "Off: the nearest of all 12 notes.");
    limitToKeyButton.onClick = [this]
    {
        if (shownLimitToKey != nullptr)
        {
            shownLimitToKey->store (limitToKeyButton.getToggleState());
            if (onKnobChanged)
                onKnobChanged();
        }
    };

    addChildComponent (playButton);
    playButton.setWantsKeyboardFocus (false);
    playButton.setTooltip ("Play this track with your computer's keys (K)");
    playButton.onClick = [this] { if (onPlay) onPlay(); };

    addAndMakeVisible (resetButton);
    resetButton.setWantsKeyboardFocus (false);
    resetButton.onClick = [this]
    {
        setAllKnobs (TrackEffects::getDefaults());
        if (pitchKnob.isVisible())
            pitchKnob.setValue (0.0);
    };

    addChildComponent (drummerButton);
    drummerButton.setWantsKeyboardFocus (false);
    drummerButton.setTooltip ("Back to the Drummer (styles, Simple/Busy, fills)");
    drummerButton.onClick = [this] { if (onShowDrummer) onShowDrummer(); };

    // The preset menu.
    addAndMakeVisible (presetMenu);
    presetMenu.setWantsKeyboardFocus (false);
    presetMenu.setTextWhenNothingSelected ("Presets...");
    presetMenu.setTooltip ("Ready-made sounds, or copy the knobs from another track");
    presetMenu.onOpen = [this] { fillPresetMenu(); };
    fillPresetMenu();

    presetMenu.onChange = [this]
    {
        const int index = presetMenu.getSelectedId() - 1;
        if (index < 0)
            return;

        if (const int other = index + 1 - firstTrackId; other >= 0)
        {
            if (other < (int) otherTracks.size())
                copySound (otherTracks[(size_t) other]);
        }
        else
            setAllKnobs (index < numVocalPresets ? vocalPresets[index].knobs
                                                 : instrumentPresets[index - numVocalPresets].knobs);

        // A preset is just a starting point: the menu goes back to "Presets..."
        // so it doesn't look stuck on a name after you've turned a knob.
        presetMenu.setSelectedId (0, juce::dontSendNotification);
    };
}

void SmartControlsPanel::fillPresetMenu()
{
    // Item IDs: 1, 2, 3... for the presets, in this order (0 means "nothing chosen"),
    // and firstTrackId, +1, +2... for the other tracks.
    presetMenu.clear (juce::dontSendNotification);
    otherTracks = getOtherTracks != nullptr ? getOtherTracks() : std::vector<TrackSound>();

    juce::PopupMenu tracks;
    for (int i = 0; i < (int) otherTracks.size(); ++i)
    {
        juce::PopupMenu::Item item (otherTracks[(size_t) i].name);
        item.setID (firstTrackId + i);
        item.setImage (std::make_unique<juce::DrawableImage> (TrackColours::makeSwatch (otherTracks[(size_t) i].colour)));
        tracks.addItem (std::move (item));
    }
    presetMenu.getRootMenu()->addSubMenu ("Copy from another track", tracks, ! otherTracks.empty());

    presetMenu.addSectionHeading ("Vocals");
    for (int i = 0; i < numVocalPresets; ++i)
        presetMenu.addItem (vocalPresets[i].name, 1 + i);
    presetMenu.addSectionHeading ("Instruments");
    for (int i = 0; i < (int) std::size (instrumentPresets); ++i)
        presetMenu.addItem (instrumentPresets[i].name, 1 + numVocalPresets + i);
}

void SmartControlsPanel::copySound (const TrackSound& from)
{
    setAllKnobs (from.knobs);
    if (! from.hasPitch || shownPitchCorrection == nullptr || shownLimitToKey == nullptr)
        return;

    // (The switch first: it can be greyed out, when the song has no key, but it's still the track's setting.)
    shownLimitToKey->store (from.limitToKey);
    limitToKeyButton.setToggleState (from.limitToKey, juce::dontSendNotification);
    pitchKnob.setValue (from.pitchCorrection);
    if (onKnobChanged)
        onKnobChanged();
}

void SmartControlsPanel::setAllKnobs (const TrackEffects::KnobValues& values)
{
    for (int i = 0; i < TrackEffects::numKnobs; ++i)
        knobs[(size_t) i].setValue (values[(size_t) i]); // (each one notifies, so the effects follow)
}

void SmartControlsPanel::setDrummerButtonVisible (bool shouldShow)
{
    if (drummerButton.isVisible() != shouldShow)
    {
        drummerButton.setVisible (shouldShow);
        resized();
    }
}

void SmartControlsPanel::setSongKey (int key)
{
    if (key == songKey)
        return;
    songKey = key;
    limitToKeyButton.setEnabled (SongKey::isSet (key));
    repaint (keyNoteArea);
}

void SmartControlsPanel::showTrack (const juce::String& newTrackName, juce::Colour newTrackColour, TrackEffects* effects,
                                    std::atomic<float>* pitchCorrection, std::atomic<bool>* limitToKey)
{
    shownLimitToKey = limitToKey;
    if (limitToKey != nullptr)
        limitToKeyButton.setToggleState (limitToKey->load(), juce::dontSendNotification);
    limitToKeyButton.setEnabled (SongKey::isSet (songKey));
    limitToKeyButton.setVisible (pitchCorrection != nullptr && limitToKey != nullptr && effects != nullptr);

    trackName = newTrackName;
    trackColour = newTrackColour;
    shownEffects = effects;
    shownPitchCorrection = pitchCorrection;

    const bool showPitch = pitchCorrection != nullptr && effects != nullptr;
    pitchKnob.setColour (juce::Slider::rotarySliderFillColourId, trackColour);
    if (showPitch)
        pitchKnob.setValue (pitchCorrection->load(), juce::dontSendNotification);
    if (pitchKnob.isVisible() != showPitch)
    {
        pitchKnob.setVisible (showPitch);
        resized();
    }

    for (int i = 0; i < TrackEffects::numKnobs; ++i)
    {
        auto& knob = knobs[(size_t) i];
        knob.setEnabled (effects != nullptr);
        knob.setColour (juce::Slider::rotarySliderFillColourId, trackColour);

        // dontSendNotification: we're SHOWING the track's settings, not changing them.
        if (effects != nullptr)
            knob.setValue (effects->getKnob (i), juce::dontSendNotification);
    }

    resetButton.setEnabled (effects != nullptr);
    presetMenu.setEnabled (effects != nullptr);
    repaint();
}

void SmartControlsPanel::setPlayButton (const juce::String& text)
{
    if (playButton.getButtonText() == text && playButton.isVisible() == text.isNotEmpty())
        return;
    playButton.setButtonText (text);
    playButton.setVisible (text.isNotEmpty());
    repaint();
}

void SmartControlsPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::radiusLarge);

    // Title on the left: "Smart Controls" and the track's name.
    auto title = getLocalBounds().removeFromLeft (titleWidth).reduced (20, 16);
    g.setColour (trackColour);
    g.fillRoundedRectangle (title.removeFromLeft (6).toFloat(), 3.0f);
    title.removeFromLeft (12);

    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textBody));
    g.drawText ("SMART CONTROLS", title.removeFromTop (18), juce::Justification::centredLeft);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (Theme::textLarge, juce::Font::bold));
    auto nameArea = title.removeFromTop (28);
    if (playButton.isVisible())
        nameArea.setRight (playButton.getX() - 8);
    g.drawText (trackName, nameArea, juce::Justification::centredLeft);

    // A name under each knob.
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (Theme::textLabel));
    for (int i = 0; i < TrackEffects::numKnobs; ++i)
    {
        const auto knobArea = knobs[(size_t) i].getBounds();
        g.drawText (TrackEffects::getKnobName (i), knobArea.withY (knobArea.getBottom()).withHeight (20),
                    juce::Justification::centred);
    }
    if (pitchKnob.isVisible())
    {
        const auto knobArea = pitchKnob.getBounds().expanded (12, 0); // (the name may be wider than the knob)
        g.drawText ("Pitch Correction", knobArea.withY (knobArea.getBottom()).withHeight (20), juce::Justification::centred);
    }
    if (limitToKeyButton.isVisible())
    {
        g.setColour (Theme::textMuted);
        g.drawFittedText (SongKey::isSet (songKey) ? "Song key: " + SongKey::name (songKey)
                                                   : juce::String ("No song key yet: pick it\nfrom KEY at the top"),
                          keyNoteArea, juce::Justification::topLeft, 2);
    }
}

void SmartControlsPanel::resized()
{
    auto area = getLocalBounds().reduced (0, 10);
    // (The same corner as the Drummer's "Play drums" button.)
    playButton.setBounds (area.removeFromLeft (titleWidth).reduced (20, 0).withTrimmedTop (10).removeFromTop (34).removeFromRight (104));
    auto buttons = area.removeFromRight (190).reduced (12, 0);
    presetMenu.setBounds (buttons.removeFromTop (buttons.getHeight() / 2).withSizeKeepingCentre (buttons.getWidth(), 28));
    if (drummerButton.isVisible())
    {
        auto row = buttons.withSizeKeepingCentre (buttons.getWidth(), 28);
        resetButton.setBounds (row.removeFromLeft (70));
        drummerButton.setBounds (row.withTrimmedLeft (8));
    }
    else
        resetButton.setBounds (buttons.withSizeKeepingCentre (80, 28));

    area.removeFromBottom (20); // room for the knob names
    const int numShown = TrackEffects::numKnobs + (pitchKnob.isVisible() ? 1 : 0);
    const int knobWidth = juce::jmin (110, area.getWidth() / numShown);
    for (auto& knob : knobs)
        knob.setBounds (area.removeFromLeft (knobWidth).reduced (12, 0));
    if (pitchKnob.isVisible())
    {
        area.removeFromLeft (8); // a little gap: it's a different kind of knob
        pitchKnob.setBounds (area.removeFromLeft (knobWidth).reduced (12, 0));

        // The switch and the song's key, beside the knob.
        auto column = area.removeFromLeft (juce::jmin (180, area.getWidth())).withTrimmedLeft (4);
        auto middle = column.withSizeKeepingCentre (column.getWidth(), 56);
        limitToKeyButton.setBounds (middle.removeFromTop (26));
        keyNoteArea = middle.withTrimmedLeft (4);
    }
}
