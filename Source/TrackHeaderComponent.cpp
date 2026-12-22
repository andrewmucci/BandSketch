#include "TrackHeaderComponent.h"
#include "Theme.h"

TrackHeaderComponent::TrackHeaderComponent()
{
    addAndMakeVisible (volumeSlider);
    volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    volumeSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    volumeSlider.setRange (0.0, 1.0);
    volumeSlider.setWantsKeyboardFocus (false); // keep the keyboard shortcuts working
    volumeSlider.setScrollWheelEnabled (false); // the wheel scrolls the tracks, not the volume (drag to change it)

    volumeSlider.setTooltip ("Volume (double-click to reset)");

    // Mute (blue when on) and Solo (yellow when on): pills, so "on" is obvious.
    for (auto* button : { &muteButton, &soloButton })
    {
        addAndMakeVisible (button);
        button->setClickingTogglesState (true);
        button->setWantsKeyboardFocus (false);
        button->setColour (juce::TextButton::textColourOffId, Theme::textMuted);
        button->onStateChange = [this] { repaint(); };
    }
    muteButton.setColour (juce::TextButton::buttonOnColourId, Theme::mute);
    muteButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    soloButton.setColour (juce::TextButton::buttonOnColourId, Theme::solo);
    soloButton.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1a1a1a));
    muteButton.setTooltip ("Mute: silence this track");
    soloButton.setTooltip ("Solo: hear only this track (and other soloed ones)");

    // Automation (a view, not a mix control, so it sits up by the name) and record-arm.
    addAndMakeVisible (automationButton);
    automationButton.setColours (Theme::warning, Theme::textMuted, juce::Colour (0xff1a1a1a));
    automationButton.setTooltip ("Show or hide the volume line, to draw how this track's volume changes. Your changes play either way.");
    addAndMakeVisible (armButton);
    armButton.setColours (Theme::record, Theme::record.withAlpha (0.55f), juce::Colours::white);
    armButton.setTooltip ("Record on this track (or click anywhere on the header)");
    armButton.onClick = [this] { if (onClick) onClick(); };

    addChildComponent (instrumentMenu); // hidden unless setShowsInstrumentMenu (true)

    addChildComponent (inputButton); // hidden unless setShowsInputButton (true)
    inputButton.setWantsKeyboardFocus (false);
    inputButton.setColour (juce::TextButton::textColourOffId, Theme::textMuted);
    inputButton.setTooltip ("Which input this track records from (Input 1 or Input 2 on your interface)");

    addChildComponent (nameEditor);
    nameEditor.setFont (juce::FontOptions (Theme::textTitle, juce::Font::bold));
    nameEditor.setInputRestrictions (40);
    nameEditor.onReturnKey = [this] { finishRenaming (true); };
    nameEditor.onEscapeKey = [this] { finishRenaming (false); };
    nameEditor.onFocusLost = [this] { finishRenaming (true); }; // clicking elsewhere keeps what you typed
    instrumentMenu.setWantsKeyboardFocus (false);
}

void TrackHeaderComponent::setTrack (const juce::String& newName, const juce::String& newDescription,
                                     juce::Colour newStripeColour)
{
    name = newName;
    description = newDescription;
    stripeColour = newStripeColour;
    repaint();
}

void TrackHeaderComponent::setInputChannel (int channel)
{
    inputButton.setButtonText ("In " + juce::String (channel + 1));
}

void TrackHeaderComponent::setDescription (const juce::String& newDescription)
{
    description = newDescription;
    repaint();
}

void TrackHeaderComponent::setRecordTarget (bool shouldBeRecordTarget)
{
    isRecordTarget = shouldBeRecordTarget;
    armButton.setToggleState (shouldBeRecordTarget, juce::dontSendNotification);
    repaint();
}

void TrackHeaderComponent::setRecording (bool isRecordingNow)
{
    if (isRecordingNow == isRecording)
        return;

    isRecording = isRecordingNow;
    if (isRecording)
        startTimerHz (30);
    else
    {
        stopTimer();
        armButton.setPulse (-1.0f);
    }
}

void TrackHeaderComponent::timerCallback()
{
    // A slow throb, about once a second.
    const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
    armButton.setPulse ((float) (0.5 + 0.5 * std::sin (t * juce::MathConstants<double>::twoPi)));
}

void TrackHeaderComponent::setSilenced (bool isSilent)
{
    if (isSilent != silenced)
    {
        silenced = isSilent;
        repaint();
    }
}

void TrackHeaderComponent::setShowsHint (bool shouldShow)
{
    if (shouldShow != showsHint)
    {
        showsHint = shouldShow;
        repaint();
    }
}

void TrackHeaderComponent::setMeterLevel (float newLevel)
{
    if (std::abs (newLevel - meterLevel) > 0.001f)
    {
        meterLevel = newLevel;
        repaint (meterArea().toNearestInt().expanded (1));
    }
}

juce::Rectangle<float> TrackHeaderComponent::meterArea() const
{
    return { 13.0f, 10.0f, 5.0f, (float) getHeight() - 20.0f };
}

// Harmony tracks have long names ("Lead Vocal Harmony High"), and the end is what tells them
// apart. So if it doesn't fit, shorten the middle first and always keep the High or Low.
static juce::String fitTrackName (const juce::String& name, const juce::Font& font, int width)
{
    const auto fits = [&] (const juce::String& text) { return juce::GlyphArrangement::getStringWidth (font, text) <= (float) width; };
    if (fits (name))
        return name;

    for (const juce::String end : { " High", " Low" })
    {
        if (! name.endsWith (" Harmony" + end))
            continue;
        auto voice = name.dropLastCharacters (end.length() + 8); // (8 = " Harmony")
        if (fits (voice + " Harm." + end))
            return voice + " Harm." + end;
        if (fits (voice + end))
            return voice + end;
        while (voice.isNotEmpty() && ! fits (voice.trimEnd() + "..." + end))
            voice = voice.dropLastCharacters (1);
        return voice.trimEnd() + "..." + end;
    }
    return name; // (anything else just gets "..." at the end)
}

void TrackHeaderComponent::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // Panel (red-tinted while it's the record track) + colour stripe.
    g.setColour (isRecordTarget ? Theme::surface.interpolatedWith (Theme::record, 0.10f) : Theme::surface);
    g.fillRoundedRectangle (bounds, Theme::radius);
    g.setColour (silenced ? stripeColour.withMultipliedSaturation (0.3f).withMultipliedAlpha (0.6f) : stripeColour);
    g.fillRoundedRectangle (bounds.withWidth (6.0f), 3.0f);
    if (isRecordTarget)
    {
        g.setColour (Theme::record.withAlpha (0.75f));
        g.drawRoundedRectangle (bounds.reduced (0.75f), Theme::radius, 1.5f);
    }

    // Level meter, right next to the stripe: green, red when close to clipping.
    if (showsMeter)
    {
        const auto meter = meterArea();
        g.setColour (Theme::well);
        g.fillRoundedRectangle (meter, 2.5f);

        const float level = juce::jlimit (0.0f, 1.0f, meterLevel);
        if (level > 0.001f)
        {
            // Shown in decibels (-60 dB to 0 dB), which matches how loud things feel.
            const float proportion = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (level) / 60.0f);
            g.setColour (level > 0.9f ? Theme::record : Theme::play);
            g.fillRoundedRectangle (meter.withTrimmedTop (meter.getHeight() * (1.0f - proportion)), 2.5f);
        }
    }

    // Name, and (on empty audio tracks) a hint.
    // The fold arrow: pointing down when open, right when folded.
    {
        const auto arrow = foldArrowArea().toFloat().withSizeKeepingCentre (9.0f, 9.0f).translated (-2.0f, 0.0f);
        juce::Path triangle;
        if (folded)
            triangle.addTriangle (arrow.getX() + 1.5f, arrow.getY(), arrow.getX() + 1.5f, arrow.getBottom(), arrow.getRight(), arrow.getCentreY());
        else
            triangle.addTriangle (arrow.getX(), arrow.getY() + 1.5f, arrow.getRight(), arrow.getY() + 1.5f, arrow.getCentreX(), arrow.getBottom());
        g.setColour (Theme::textMuted);
        g.fillPath (triangle);
    }

    const int rightButtons = folded ? 120 : (inputButton.isVisible() ? 116 : 64);
    auto text = getLocalBounds().withTrimmedLeft (contentLeft + foldArrowWidth).withTrimmedRight (rightButtons).withTrimmedTop (8);
    g.setColour (silenced ? Theme::textFaint : Theme::text);
    const juce::Font nameFont (juce::FontOptions (Theme::textTitle, juce::Font::bold));
    g.setFont (nameFont);
    g.drawText (fitTrackName (name, nameFont, text.getWidth()), text.removeFromTop (22), juce::Justification::centredLeft, true);
    if (! instrumentMenu.isVisible() && showsHint && ! folded)
    {
        g.setColour (Theme::textFaint);
        g.setFont (juce::FontOptions (Theme::textSmall));
        g.drawText (description, text.removeFromTop (20).withTrimmedTop (2), juce::Justification::centredLeft, true);
    }
}

void TrackHeaderComponent::resized()
{
    auto area = getLocalBounds().withTrimmedLeft (contentLeft).withTrimmedRight (10).reduced (0, 8);

    if (folded)
    {
        // One row: the name (painted), then Mute, Solo and record on the right.
        // The rest is tucked away until you open the track again.
        auto row = area.removeFromTop (24);
        armButton.setBounds (row.removeFromRight (28));
        row.removeFromRight (6);
        soloButton.setBounds (row.removeFromRight (30).reduced (0, 1));
        row.removeFromRight (4);
        muteButton.setBounds (row.removeFromRight (30).reduced (0, 1));
        for (auto* hidden : std::initializer_list<juce::Component*> { &automationButton, &inputButton, &volumeSlider, &instrumentMenu })
            hidden->setBounds ({});
        return;
    }

    // Top row: the name (painted), automation and arm on the right.
    auto top = area.removeFromTop (24);
    armButton.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    automationButton.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    inputButton.setBounds (top.removeFromRight (48));

    // Bottom row: volume, then M and S.
    auto bottom = area.removeFromBottom (22);
    soloButton.setBounds (bottom.removeFromRight (30));
    bottom.removeFromRight (4);
    muteButton.setBounds (bottom.removeFromRight (30));
    bottom.removeFromRight (10);
    volumeSlider.setBounds (bottom.withTrimmedLeft (-6)); // (the thumb's own margin lines it up with the name)

    // The middle row: the instrument picker (instrument tracks).
    instrumentMenu.setBounds (area.withTrimmedTop (2).withTrimmedBottom (2).withTrimmedLeft (-6));
}

void TrackHeaderComponent::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (event.y < 34 && ! foldArrowArea().contains (event.getPosition()) && onRenameRequested) // on the name
        onRenameRequested();
}

void TrackHeaderComponent::startRenaming (const juce::String& currentName)
{
    nameEditor.setBounds (getLocalBounds().reduced (16, 6).removeFromTop (26).withTrimmedRight (40).withTrimmedLeft (contentLeft + foldArrowWidth - 22));
    nameEditor.setText (currentName, false);
    nameEditor.setVisible (true);
    nameEditor.grabKeyboardFocus();
    nameEditor.selectAll();
}

void TrackHeaderComponent::finishRenaming (bool keepNewName)
{
    if (! nameEditor.isVisible())
        return; // (already finished: Enter, then losing focus, would otherwise do it twice)

    nameEditor.setVisible (false);
    const auto newName = nameEditor.getText().trim();

    // Hand the keyboard back to the main window, so Space, Ctrl+Z, etc. work again.
    for (auto* parent = getParentComponent(); parent != nullptr; parent = parent->getParentComponent())
        if (parent->getWantsKeyboardFocus())
        {
            parent->grabKeyboardFocus();
            break;
        }

    if (keepNewName && newName.isNotEmpty() && onRename)
        onRename (newName);
}

void TrackHeaderComponent::setHasAutomation (bool hasVolumeChanges)
{
    if (hasAutomation == hasVolumeChanges)
        return;
    hasAutomation = hasVolumeChanges;
    automationButton.setColours (Theme::warning, hasAutomation ? Theme::warning : Theme::textMuted, juce::Colour (0xff1a1a1a));
    automationButton.repaint();
}

void TrackHeaderComponent::setFolded (bool shouldBeFolded)
{
    if (folded == shouldBeFolded)
        return;
    folded = shouldBeFolded;
    resized();
    repaint();
}

void TrackHeaderComponent::mouseDown (const juce::MouseEvent& event)
{
    // The fold arrow: fold or open the track (and nothing else).
    pressedFoldArrow = ! event.mods.isPopupMenu() && foldArrowArea().contains (event.getPosition());
    if (pressedFoldArrow)
    {
        if (onFoldClicked)
            onFoldClicked();
        return;
    }

    if (onClick)
        onClick();

    if (event.mods.isPopupMenu() && onRightClick) // right-click
        onRightClick();
}

void TrackHeaderComponent::mouseDrag (const juce::MouseEvent& event)
{
    if (! event.mods.isPopupMenu() && ! pressedFoldArrow && onDragged)
        onDragged (event);
}

void TrackHeaderComponent::mouseUp (const juce::MouseEvent& event)
{
    if (onDragEnded)
        onDragEnded (event);
}
