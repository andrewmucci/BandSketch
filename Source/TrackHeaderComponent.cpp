#include "TrackHeaderComponent.h"
#include "Theme.h"

TrackHeaderComponent::TrackHeaderComponent()
{
    addAndMakeVisible (volumeSlider);
    volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    volumeSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    volumeSlider.setRange (0.0, 1.0);
    volumeSlider.setWantsKeyboardFocus (false); // keep the keyboard shortcuts working

    // Mute (blue when on) and Solo (yellow when on), like most DAWs.
    for (auto* button : { &muteButton, &soloButton })
    {
        addAndMakeVisible (button);
        button->setClickingTogglesState (true);
        button->setWantsKeyboardFocus (false);
        button->setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        button->onStateChange = [this] { repaint(); }; // (the name dims while muted)
    }
    muteButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff42a5f5));
    soloButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffca28));
    addAndMakeVisible (automationButton);
    automationButton.setWantsKeyboardFocus (false);
    automationButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe8c547));
    automationButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    automationButton.setTooltip ("Automation: draw how this track's volume changes over time");
    muteButton.setTooltip ("Mute: silence this track");
    soloButton.setTooltip ("Solo: hear only this track (and other soloed ones)");

    addChildComponent (instrumentMenu); // hidden unless setShowsInstrumentMenu (true)

    addChildComponent (nameEditor);
    nameEditor.setFont (juce::FontOptions (17.0f, juce::Font::bold));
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

void TrackHeaderComponent::setDescription (const juce::String& newDescription)
{
    description = newDescription;
    repaint();
}

void TrackHeaderComponent::setRecordTarget (bool shouldBeRecordTarget)
{
    isRecordTarget = shouldBeRecordTarget;
    repaint();
}

void TrackHeaderComponent::setMeterLevel (float newLevel)
{
    if (std::abs (newLevel - meterLevel) > 0.001f)
    {
        meterLevel = newLevel;
        repaint();
    }
}

void TrackHeaderComponent::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const juce::Colour recordRed (0xffe53935);

    // Panel + colour stripe.
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (stripeColour);
    g.fillRoundedRectangle (bounds.withWidth (8.0f), 4.0f);

    // The record track gets a red outline and a red dot.
    if (isRecordTarget)
    {
        g.setColour (recordRed);
        g.drawRoundedRectangle (bounds.reduced (1.0f), 8.0f, 2.0f);
        g.fillEllipse ((float) getWidth() - 38.0f, 12.0f, 10.0f, 10.0f);
    }

    // Name and description.
    auto text = getLocalBounds().reduced (20, 8);
    g.setColour (muteButton.getToggleState() ? juce::Colours::grey : juce::Colours::white);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText (name, text.removeFromTop (22), juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (13.0f));
    if (! instrumentMenu.isVisible())
        g.drawText (description, text.removeFromTop (18), juce::Justification::centredLeft);

    const auto sliderBounds = volumeSlider.getBounds();
    g.drawText ("Vol", sliderBounds.withX (sliderBounds.getX() - 40).withWidth (34), juce::Justification::centredRight);

    // Level meter: green normally, red when close to clipping.
    if (showsMeter)
    {
        const auto meter = juce::Rectangle<float> ((float) getWidth() - 16.0f, 10.0f, 8.0f, (float) getHeight() - 20.0f);
        g.setColour (juce::Colour (0xff17181b));
        g.fillRoundedRectangle (meter, 3.0f);

        const float level = juce::jlimit (0.0f, 1.0f, meterLevel);
        if (level > 0.001f)
        {
            // Shown in decibels (-60 dB to 0 dB), which matches how loud things feel.
            const float proportion = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (level) / 60.0f);
            g.setColour (level > 0.9f ? juce::Colours::red : juce::Colours::limegreen);
            g.fillRoundedRectangle (meter.withTrimmedTop (meter.getHeight() * (1.0f - proportion)), 3.0f);
        }
    }
}

void TrackHeaderComponent::resized()
{
    auto bottomRow = getLocalBounds().reduced (20, 8).removeFromBottom (26).withTrimmedLeft (40);
    soloButton.setBounds (bottomRow.removeFromRight (26).reduced (0, 2));
    bottomRow.removeFromRight (4);
    muteButton.setBounds (bottomRow.removeFromRight (26).reduced (0, 2));
    bottomRow.removeFromRight (4);
    automationButton.setBounds (bottomRow.removeFromRight (26).reduced (0, 2));
    bottomRow.removeFromRight (8);
    volumeSlider.setBounds (bottomRow);
    instrumentMenu.setBounds (20, 31, getWidth() - 70, 20); // the description's line
}

void TrackHeaderComponent::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (event.y < 34 && onRenameRequested) // on the name
        onRenameRequested();
}

void TrackHeaderComponent::startRenaming (const juce::String& currentName)
{
    nameEditor.setBounds (getLocalBounds().reduced (16, 6).removeFromTop (26).withTrimmedRight (40));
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

void TrackHeaderComponent::mouseDown (const juce::MouseEvent& event)
{
    if (onClick)
        onClick();

    if (event.mods.isPopupMenu() && onRightClick) // right-click
        onRightClick();
}
